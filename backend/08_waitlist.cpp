#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
Result<QueueInfo> LibraryService::joinWaitlist(Id bookId)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    if (!bookId || waitlistPickupHours < 1)
        return {std::nullopt, Error::InvalidInput, "请检查书目编号及排队取书期限"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启排队事务失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书目ID FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备锁定书目失败"};
    q.addBindValue(bookId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "锁定书目失败"};
    if (!q.next()) {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取书目失败"};
        return {std::nullopt, Error::NotFound, "未找到书目"};
    }
    q.finish();

    auto active = requireReservationReader();
    if (!active.data) return {std::nullopt, active.code, active.message};
    // 已到期的名额先交给原队列。入队本身只插入排队记录。
    auto expired = processExpiredReservations(bookId);
    if (!expired.data)
        return {std::nullopt, expired.code, expired.message};
    auto allocated = allocateWaitlist(bookId);
    if (!allocated.data)
        return {std::nullopt, allocated.code, allocated.message};

    if (!q.prepare("SELECT b.可借出数, "
                   "EXISTS(SELECT 1 FROM 排队信息表 WHERE 书目ID=b.书目ID AND 读者ID=? AND 排队状态='排队中'), "
                   "EXISTS(SELECT 1 FROM 预约信息表 WHERE 书目ID=b.书目ID AND 读者ID=? AND 预约状态='待取书'), "
                   "EXISTS(SELECT 1 FROM 实体书表 WHERE 书目ID=b.书目ID) "
                   "FROM 图书信息表 b WHERE b.书目ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备检查排队条件失败"};
    q.addBindValue(current->id);
    q.addBindValue(current->id);
    q.addBindValue(bookId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "检查排队条件失败"};
    Result<QueueInfo> result;
    if (q.value(1).toBool() || q.value(2).toBool())
        result = {std::nullopt, Error::DuplicateRequest, "已排队或已取得预约，请查看我的预约"};
    else if (!q.value(3).toBool())
        result = {std::nullopt, Error::InvalidInput, "该书目尚未登记实体书，不能排队"};
    else if (q.value(0).toUInt() > 0)
        result = {std::nullopt, Error::StockAvailable, "已有可借名额，请刷新后直接预约"};
    q.finish();

    if (result.code == Error::None) {
        if (!q.prepare("INSERT INTO 排队信息表 (书目ID,读者ID,排队状态,入队时间) VALUES (?,?,'排队中',CURRENT_TIMESTAMP)"))
            return {std::nullopt, Error::DatabaseError, "准备入队失败"};
        q.addBindValue(bookId);
        q.addBindValue(current->id);
        if (!q.exec() || !q.lastInsertId().toUInt())
            return {std::nullopt, Error::DatabaseError, "写入排队记录失败"};
        auto rows = readMyQueue(q.lastInsertId().toUInt());
        if (!rows.data)
            return {std::nullopt, rows.code, rows.message};
        result.data = rows.data->first();
    }
    // 页面显示的库存可能过时。即使不再需要排队，也保留前面已完成的递补。
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交排队事务失败"};
    rollback.dismiss();
    return result;
}

Result<QueueInfo> LibraryService::cancelWaitlist(Id queueId)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    if (!queueId)
        return {std::nullopt, Error::InvalidInput, "请输入排队编号"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    auto original = readMyQueue(queueId);
    if (!original.data)
        return {std::nullopt, original.code, original.message};
    Id bookId = original.data->first().bookId;
    if (!db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启取消排队事务失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书目ID FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备锁定书目失败"};
    q.addBindValue(bookId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "锁定书目失败"};
    q.finish();

    // 若馆员刚上架、这条记录已经转为预约，不能替读者取消那份预约。
    if (!q.prepare("UPDATE 排队信息表 SET 排队状态='已取消',办结时间=CURRENT_TIMESTAMP "
                   "WHERE 排队ID=? AND 读者ID=? AND 书目ID=? AND 排队状态='排队中'"))
        return {std::nullopt, Error::DatabaseError, "准备取消排队失败"};
    q.addBindValue(queueId);
    q.addBindValue(current->id);
    q.addBindValue(bookId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "取消排队失败"};
    auto rows = readMyQueue(queueId);
    if (!rows.data)
        return {std::nullopt, rows.code, rows.message};
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交取消排队失败"};
    rollback.dismiss();
    return {rows.data->first(), Error::None, {}};
}

Result<MyReservations> LibraryService::getMyReservations()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    auto refreshed = refreshExpiredReservations();
    if (!refreshed.data)
        return {std::nullopt, refreshed.code, refreshed.message};
    if (!db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启预约列表查询失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    MyReservations result;
    QSqlQuery q(db);
    if (!q.prepare("SELECT r.预约ID,r.书目ID,b.书名,r.名额分配时间,r.取书截止时间,r.预约状态,r.关联排队ID "
                   "FROM 预约信息表 r JOIN 图书信息表 b ON b.书目ID=r.书目ID WHERE r.读者ID=? "
                   "ORDER BY (r.预约状态='待取书') DESC,r.名额分配时间 DESC,r.预约ID DESC"))
        return {std::nullopt, Error::DatabaseError, "准备查询预约列表失败"};
    q.addBindValue(current->id);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询预约列表失败"};
    while (q.next()) {
        ReservationReceipt item{};
        item.readerId = current->id;
        item.readerName = current->name;
        item.reservationId = q.value(0).toUInt();
        item.bookId = q.value(1).toUInt();
        item.title = q.value(2).toString();
        item.allocatedAt = databaseTime(q.value(3));
        item.expiresAt = databaseTime(q.value(4));
        item.status = q.value(5).toString();
        item.queueId = q.value(6).toUInt();
        result.reservations.append(item);
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取预约列表失败"};
    q.finish();
    auto rows = readMyQueue();
    if (!rows.data)
        return {std::nullopt, rows.code, rows.message};
    result.queues = *rows.data;
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "结束预约列表查询失败"};
    rollback.dismiss();
    return {result, Error::None, {}};
}

// 指定编号查一条，省略编号查本人全部记录。顺位与第五批递补的排序保持一致。
Result<QList<QueueInfo>> LibraryService::readMyQueue(std::optional<Id> queueId)
{
    QString sql =
        "SELECT w.排队ID,w.书目ID,b.书名,w.入队时间,w.排队状态,w.办结时间,r.预约ID,r.取书截止时间, "
        "CASE WHEN w.排队状态='排队中' THEN 1+(SELECT COUNT(*) FROM 排队信息表 p "
        "JOIN 读者信息表 u ON u.读者ID=p.读者ID "
        "WHERE p.书目ID=w.书目ID AND p.排队状态='排队中' AND " + eligibleWaiterSql + " AND "
        "(p.入队时间<w.入队时间 OR (p.入队时间=w.入队时间 AND p.排队ID<w.排队ID))) END "
        "FROM 排队信息表 w JOIN 图书信息表 b ON b.书目ID=w.书目ID "
        "LEFT JOIN 预约信息表 r ON r.关联排队ID=w.排队ID AND r.读者ID=w.读者ID AND r.书目ID=w.书目ID "
        "WHERE w.读者ID=?";
    if (queueId)
        sql += " AND w.排队ID=?";
    sql += " ORDER BY (w.排队状态='排队中') DESC,w.入队时间 DESC,w.排队ID DESC";
    QSqlQuery q(db);
    if (!q.prepare(sql))
        return {std::nullopt, Error::DatabaseError, "准备查询排队记录失败"};
    q.addBindValue(current->id);
    if (queueId)
        q.addBindValue(*queueId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询排队记录失败"};
    QList<QueueInfo> rows;
    while (q.next()) {
        QueueInfo item;
        item.readerId = current->id;
        item.queueId = q.value(0).toUInt();
        item.bookId = q.value(1).toUInt();
        item.title = q.value(2).toString();
        item.joinedAt = databaseTime(q.value(3));
        item.status = q.value(4).toString();
        item.finishedAt = databaseTime(q.value(5));
        if (!q.isNull(6)) {
            item.reservationId = q.value(6).toUInt();
            item.expiresAt = databaseTime(q.value(7));
        }
        if (!q.isNull(8))
            item.position = q.value(8).toULongLong();
        rows.append(item);
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取排队记录失败"};
    if (queueId && rows.isEmpty())
        return {std::nullopt, Error::NotFound, "未找到本人的排队记录"};
    return {rows, Error::None, {}};
}
}
