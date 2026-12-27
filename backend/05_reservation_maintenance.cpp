#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QTimer>
#include <QSqlDriver>
#include <QDebug>

namespace library {
// u 是读者信息表。与 readReaderStatus 保持一致，迟还后也要管理员解封。
// 只跳过暂时不具备资格的队员，不改其入队时间或排队状态。
QString LibraryService::capacitySql(bool lock)
{
    return QString("(SELECT COUNT(*) FROM 借阅信息表 cl WHERE cl.读者ID=u.读者ID AND cl.实际归还时间 IS NULL%3)"
            "+(SELECT COUNT(*) FROM 预约信息表 cr WHERE cr.读者ID=u.读者ID AND cr.预约状态='待取书' "
            "AND cr.取书截止时间>CURRENT_TIMESTAMP%3) < CASE u.读者类型 WHEN '学生' THEN %1 WHEN '教职工' THEN %2 ELSE 0 END")
        .arg(studentLimit).arg(staffLimit).arg(lock?" FOR UPDATE":"");
}

const QString LibraryService::eligibleWaiterSql = capacitySql(false) + " AND " +
    "u.账号状态='正常' AND NOT EXISTS ("
    "SELECT 1 FROM 借阅信息表 l LEFT JOIN 逾期解封表 x ON x.借阅ID=l.借阅ID "
    "WHERE l.读者ID=u.读者ID AND x.借阅ID IS NULL "
    "AND COALESCE(l.实际归还时间,CURRENT_TIMESTAMP)>l.应还时间)";

// 跳过禁借队员后可能仍有库存。解封时即使没有预约到期，也要重新检查这类书目。
static const QString availableQueueSql =
    "SELECT w.书目ID FROM 排队信息表 w JOIN 图书信息表 b ON b.书目ID=w.书目ID "
    "JOIN 读者信息表 u ON u.读者ID=w.读者ID "
    "WHERE b.可借出数>0 AND w.排队状态='排队中' AND ";

// 只修改“待取书”且已经到期的行。数据库返回的修改行数就是要释放的名额数。
Result<qint64> LibraryService::processExpiredReservations(Id bookId)
{
    QSqlQuery q(db);
    if (!q.prepare("UPDATE 预约信息表 SET 预约状态='已过期' WHERE 书目ID=? "
                   "AND 预约状态='待取书' AND 取书截止时间<=CURRENT_TIMESTAMP"))
        return {std::nullopt, Error::DatabaseError, "准备到期查询失败"};
    q.addBindValue(bookId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "处理到期预约失败"};
    qint64 count = q.numRowsAffected();
    if (count == 0)
        return {count, Error::None, {}};

    if (!q.prepare("UPDATE 图书信息表 SET 被预订数=被预订数-?, 可借出数=可借出数+? "
                   "WHERE 书目ID=? AND 被预订数>=?"))
        return {std::nullopt, Error::DatabaseError, "准备释放名额失败"};
    q.addBindValue(count);
    q.addBindValue(count);
    q.addBindValue(bookId);
    q.addBindValue(count);
    if (!q.exec() || q.numRowsAffected() != 1)
        return {std::nullopt, Error::DatabaseError, "无法释放名额，请检查被预订数"};
    return {count, Error::None, {}};
}

// 调用方已锁住书目。每个可借名额只分给一位排队读者，待上架的册不参与分配。
Result<QList<ReservationInfo>> LibraryService::allocateWaitlist(Id bookId)
{
    QSqlQuery q(db);
    if (!q.prepare("SELECT 可借出数,书名 FROM 图书信息表 WHERE 书目ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备查询名额失败"};
    q.addBindValue(bookId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "读取可借名额失败"};
    qint64 available = q.value(0).toLongLong();
    QString bookTitle = q.value(1).toString();
    q.finish();
    QList<ReservationInfo> allocated;
    if (available == 0)
        return {allocated, Error::None, {}};

    // 先过滤停用和禁借读者，再按名额截取，避免队首被跳过后浪费名额。
    const QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT w.排队ID,w.读者ID FROM 排队信息表 w "
                   "JOIN 读者信息表 u ON u.读者ID=w.读者ID "
                   "WHERE w.书目ID=? AND w.排队状态='排队中' AND " + eligibleWaiterSql +
                   " ORDER BY w.入队时间,w.排队ID LIMIT ?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备查询队列失败"};
    q.addBindValue(bookId);
    q.addBindValue(available);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "读取排队记录失败"};
    while (q.next()) {
        ReservationInfo item{};
        item.bookId = bookId;
        item.queueId = q.value(0).toUInt();
        item.readerId = q.value(1).toUInt();
        allocated.append(item);
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取排队名单失败"};
    q.finish();

    // 从数据库当前时间起算递补保留期限。
    QString deadline = "DATE_ADD(CURRENT_TIMESTAMP, INTERVAL ? HOUR)";
    for (ReservationInfo &item : allocated) {
        if (!q.prepare("INSERT INTO 预约信息表 (书目ID,读者ID,关联排队ID,取书截止时间) "
                       "VALUES (?,?,?," + deadline + ")"))
            return {std::nullopt, Error::DatabaseError, "准备生成递补预约失败"};
        q.addBindValue(bookId);
        q.addBindValue(item.readerId);
        q.addBindValue(item.queueId);
        q.addBindValue(waitlistPickupHours);
        if (!q.exec())
            return {std::nullopt, Error::DatabaseError, "写入递补预约失败"};
        item.reservationId = q.lastInsertId().toUInt();

        if (!q.prepare("UPDATE 排队信息表 SET 排队状态='已转预约',办结时间=CURRENT_TIMESTAMP "
                       "WHERE 排队ID=? AND 排队状态='排队中'"))
            return {std::nullopt, Error::DatabaseError, "准备办结排队失败"};
        q.addBindValue(item.queueId);
        if (!q.exec() || q.numRowsAffected() != 1)
            return {std::nullopt, Error::DatabaseError, "排队状态已变化，请刷新"};

        // 从新预约读取实际保存的时间，供后续上架、取消等调用方展示回执。
        if (!q.prepare("SELECT 名额分配时间,取书截止时间,预约状态 FROM 预约信息表 WHERE 预约ID=?"))
            return {std::nullopt, Error::DatabaseError, "准备查询回执失败"};
        q.addBindValue(item.reservationId);
        if (!q.exec() || !q.next())
            return {std::nullopt, Error::DatabaseError, "读取新预约失败"};
        item.allocatedAt = databaseTime(q.value(0));
        item.expiresAt = databaseTime(q.value(1));
        item.status = q.value(2).toString();
        q.finish();
        PersonalMessage message;
        message.type = "排队转预约";
        message.title = "排队成功，请按时取书";
        message.bookId = bookId;
        message.reservationId = item.reservationId;
        message.body = QString("《%1》已为你保留，请在 %2 前持书到自助机或柜台办理借出。")
                           .arg(bookTitle, item.expiresAt.toString("yyyy-MM-dd HH:mm:ss"));
        auto sent = sendPersonalMessage(item.readerId, message);
        if (!sent.data)
            return {std::nullopt, sent.code, sent.message};
    }

    if (!allocated.isEmpty()) {
        if (!q.prepare("UPDATE 图书信息表 SET 可借出数=可借出数-?,被预订数=被预订数+? "
                       "WHERE 书目ID=? AND 可借出数>=?"))
            return {std::nullopt, Error::DatabaseError, "准备分配库存失败"};
        q.addBindValue(allocated.size());
        q.addBindValue(allocated.size());
        q.addBindValue(bookId);
        q.addBindValue(allocated.size());
        if (!q.exec() || q.numRowsAffected() != 1)
            return {std::nullopt, Error::DatabaseError, "可借名额不足，递补失败"};
    }
    return {allocated, Error::None, {}};
}

// 启动或定时刷新时调用。每个书目单独提交，失败后下次刷新可继续处理。
Result<ReservationRefresh> LibraryService::refreshExpiredReservations()
{
    if (waitlistPickupHours < 1)
        return {std::nullopt, Error::InvalidInput, "排队取书期限须大于零"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QSqlQuery query(db);
    if (!query.exec("SELECT 书目ID FROM 预约信息表 WHERE 预约状态='待取书' "
                    "AND 取书截止时间<=CURRENT_TIMESTAMP UNION " + availableQueueSql +
                    eligibleWaiterSql + " ORDER BY 书目ID"))
        return {std::nullopt, Error::DatabaseError, "查询待维护书目失败"};
    QList<Id> ids;
    while (query.next())
        ids.append(query.value(0).toUInt());
    if (query.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取到期书目失败"};
    query.finish();

    ReservationRefresh totals;
    QStringList failures;
    for (Id id : ids) {
        auto result = refreshBookReservations(id);
        if (!result.data) {
            failures << QString("书目 %1：%2").arg(id).arg(result.message);
            continue; // 单本库存异常不能阻塞后面所有书目的递补。
        }
        totals.books += result.data->books;
        totals.expired += result.data->expired;
        totals.allocated += result.data->allocated;
    }
    if (!failures.isEmpty())
        return {std::nullopt, Error::DatabaseError, failures.join("；")};
    return {totals, Error::None, {}};
}

// 仅读取某本书时先检查是否到期，正常情况下无需开启写事务。
Result<ReservationRefresh> LibraryService::refreshBookReservations(Id bookId)
{
    QSqlQuery q(db);
    if (!q.prepare("SELECT 书目ID FROM 预约信息表 WHERE 书目ID=? AND 预约状态='待取书' "
                   "AND 取书截止时间<=CURRENT_TIMESTAMP UNION ALL " + availableQueueSql +
                   "w.书目ID=? AND " + eligibleWaiterSql + " LIMIT 1"))
        return {std::nullopt, Error::DatabaseError, "准备检查预约和递补失败"};
    q.addBindValue(bookId);
    q.addBindValue(bookId);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "查询预约到期失败"};
    if (!q.isValid()) return {ReservationRefresh{}, Error::None, {}};
    q.finish();
    if (waitlistPickupHours < 1)
        return {std::nullopt, Error::InvalidInput, "排队取书期限须大于零"};
    if (!db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启预约事务失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书目ID FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备锁定书目失败"};
    q.addBindValue(bookId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "锁定书目失败"};
    q.finish();
    auto expired = processExpiredReservations(bookId);
    if (!expired.data) return {std::nullopt, expired.code, expired.message};
    auto allocated = allocateWaitlist(bookId);
    if (!allocated.data) return {std::nullopt, allocated.code, allocated.message};
    if (!db.commit()) return {std::nullopt, Error::DatabaseError, "提交预约刷新失败"};
    rollback.dismiss();
    ReservationRefresh totals;
    totals.expired = *expired.data;
    totals.allocated = allocated.data->size();
    totals.books = totals.expired || totals.allocated;
    return {totals, Error::None, {}};
}

// 一个连接只挂一个定时器，随 SQL 驱动销毁。回调不保存服务指针，也不延长连接寿命。
Result<ReservationRefresh> LibraryService::startReservationMaintenance()
{
    if (!db.isOpen()) return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    if (waitlistPickupHours < 1)
        return {std::nullopt, Error::InvalidInput, "排队取书期限须大于零"};
    const QString name = "libraryReservationTimer";
    auto *timer = db.driver()->findChild<QTimer *>(name, Qt::FindDirectChildrenOnly);
    if (!timer) {
        timer = new QTimer(db.driver());
        timer->setObjectName(name);
        timer->setTimerType(Qt::PreciseTimer);
        const QString connection = db.connectionName();
        QObject::connect(timer, &QTimer::timeout, timer, [connection, hours = waitlistPickupHours] {
            if (!QSqlDatabase::contains(connection)) return;
            auto handle = QSqlDatabase::database(connection, false);
            if (!handle.isOpen()) return;
            auto result = LibraryService(handle, hours).refreshExpiredReservations();
            if (!result.data) qWarning() << "预约定时刷新失败" << result.message;
        });
        timer->start(60000);
    }
    return refreshExpiredReservations();
}
}
