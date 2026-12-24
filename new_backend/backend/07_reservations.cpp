#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 调用方已锁定读者。锁定读取避免并发提交沿用旧快照。
Result<Id> LibraryService::requireCapacity(Id readerId)
{
    QSqlQuery q(db);
    const QString check = capacitySql(true);
    if (!q.prepare("SELECT " + check + ",u.读者类型 FROM 读者信息表 u WHERE u.读者ID=? FOR UPDATE"))
        return {std::nullopt, Error::DatabaseError, "准备查询借阅额度失败"};
    q.addBindValue(readerId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "查询借阅额度失败"};
    if (!q.value(0).toBool())
        return {std::nullopt, Error::LimitReached, QString("在借与待取书合计已达 %1 册上限，请先归还图书或取消预约。")
            .arg(q.value(1).toString()=="学生"?studentLimit:staffLimit)};
    return {readerId, Error::None, {}};
}

// 查看、取消、退出和核销已有预约不占用新名额。
Result<Id> LibraryService::requireReservationReader()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    auto reader = readReaderStatus(current->id);
    if (!reader.data) return {std::nullopt, reader.code, reader.message};
    if (reader.data->restriction == Error::BorrowRestricted)
        return {std::nullopt, Error::BorrowRestricted, "逾期禁借期间不能预约或排队，请联系管理员解封。"};
    if (reader.data->restriction == Error::Forbidden)
        return {std::nullopt, Error::Forbidden, "账号已停用，无法提交新申请"};
    return requireCapacity(current->id);
}

Result<ReservationReceipt> LibraryService::reserveBook(Id bookId)
{
    return handleReservation(bookId, ReservationAction::Reserve);
}

Result<ReservationReceipt> LibraryService::getMyReservationReceipt(Id reservationId)
{
    return handleReservation(reservationId, ReservationAction::View);
}

Result<ReservationReceipt> LibraryService::cancelReservation(Id reservationId)
{
    return handleReservation(reservationId, ReservationAction::Cancel);
}

Result<ReservationReceipt> LibraryService::handleReservation(Id id, ReservationAction action)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    if (!id || waitlistPickupHours < 1)
        return {std::nullopt, Error::InvalidInput, "请检查编号和排队取书期限"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};

    Id readerId = current->id;
    Id bookId = id;
    Id reservationId = 0;
    // 只用本人的预约定位书目，避免暴露他人的申请。事务内还会再次核对。
    if (action != ReservationAction::Reserve) {
        reservationId = id;
        QSqlQuery lookup(db);
        if (!lookup.prepare("SELECT 书目ID FROM 预约信息表 WHERE 预约ID=? AND 读者ID=?"))
            return {std::nullopt, Error::DatabaseError, "准备查询预约失败"};
        lookup.addBindValue(id);
        lookup.addBindValue(readerId);
        if (!lookup.exec() || (!lookup.next() && lookup.lastError().isValid()))
            return {std::nullopt, Error::DatabaseError, "查询预约失败"};
        if (!lookup.isValid())
            return {std::nullopt, Error::NotFound, "未找到本人的预约"};
        bookId = lookup.value(0).toUInt();
    }

    if (!db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启预约事务失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书名 FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备锁定书目失败"};
    q.addBindValue(bookId);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "锁定书目失败"};
    if (!q.isValid())
        return {std::nullopt, Error::NotFound, "未找到书目"};
    ReservationReceipt receipt{};
    receipt.title = q.value(0).toString();
    receipt.readerName = current->name;
    receipt.readerId = readerId;
    receipt.bookId = bookId;
    q.finish();
    if (action == ReservationAction::Reserve) {
        auto active = requireReservationReader();
        if (!active.data) return {std::nullopt, active.code, active.message};
    }

    auto expired = processExpiredReservations(bookId);
    if (!expired.data)
        return {std::nullopt, expired.code, expired.message};

    // 只有这次确实从待取书变为已取消，才释放一个名额。
    if (action == ReservationAction::Cancel) {
        if (!q.prepare("UPDATE 预约信息表 SET 预约状态='已取消' WHERE 预约ID=? AND 读者ID=? "
                       "AND 书目ID=? AND 预约状态='待取书' AND 取书截止时间>CURRENT_TIMESTAMP"))
            return {std::nullopt, Error::DatabaseError, "准备取消预约失败"};
        q.addBindValue(id);
        q.addBindValue(readerId);
        q.addBindValue(bookId);
        if (!q.exec())
            return {std::nullopt, Error::DatabaseError, "取消预约失败"};
        if (q.numRowsAffected() == 1) {
            if (!q.prepare("UPDATE 图书信息表 SET 被预订数=被预订数-1,可借出数=可借出数+1 "
                           "WHERE 书目ID=? AND 被预订数>0"))
                return {std::nullopt, Error::DatabaseError, "准备释放名额失败"};
            q.addBindValue(bookId);
            if (!q.exec() || q.numRowsAffected() != 1)
                return {std::nullopt, Error::DatabaseError, "释放预约名额失败"};
        }
    }

    // 先满足队列，再允许直接预约。即使本次没有余量，也要保存已完成的递补。
    auto allocated = allocateWaitlist(bookId);
    if (!allocated.data)
        return {std::nullopt, allocated.code, allocated.message};
    Error outcome = Error::None;
    QString message;
    if (action == ReservationAction::Reserve) {
        if (!q.prepare("SELECT (SELECT 预约ID FROM 预约信息表 WHERE 书目ID=? AND 读者ID=? "
                       "AND 预约状态='待取书'), EXISTS(SELECT 1 FROM 排队信息表 WHERE 书目ID=? "
                       "AND 读者ID=? AND 排队状态='排队中')"))
            return {std::nullopt, Error::DatabaseError, "准备检查重复申请失败"};
        q.addBindValue(bookId);
        q.addBindValue(readerId);
        q.addBindValue(bookId);
        q.addBindValue(readerId);
        if (!q.exec() || !q.next())
            return {std::nullopt, Error::DatabaseError, "检查重复申请失败"};
        reservationId = q.value(0).toUInt();
        bool waiting = q.value(1).toBool();
        q.finish();
        if (reservationId || waiting) {
            outcome = Error::DuplicateRequest;
            message = reservationId ? "已有待取书预约，已返回原回执" : "该书已在排队中";
        } else {
            if (!q.prepare("UPDATE 图书信息表 SET 可借出数=可借出数-1,被预订数=被预订数+1 "
                           "WHERE 书目ID=? AND 可借出数>0"))
                return {std::nullopt, Error::DatabaseError, "准备预留名额失败"};
            q.addBindValue(bookId);
            if (!q.exec())
                return {std::nullopt, Error::DatabaseError, "预留名额失败"};
            if (q.numRowsAffected() == 0) {
                outcome = Error::NoStock;
                message = "暂无可借名额，可选择排队";
            } else {
                QString deadline = "DATE_ADD(CURRENT_TIMESTAMP, INTERVAL 2 HOUR)";
                if (!q.prepare("INSERT INTO 预约信息表 (书目ID,读者ID,取书截止时间) VALUES (?,?," + deadline + ")"))
                    return {std::nullopt, Error::DatabaseError, "准备创建预约失败"};
                q.addBindValue(bookId);
                q.addBindValue(readerId);
                if (!q.exec() || !q.lastInsertId().toUInt())
                    return {std::nullopt, Error::DatabaseError, "创建预约失败"};
                reservationId = q.lastInsertId().toUInt();
            }
        }
    }

    // 新申请、已有申请、查看和取消都从数据库读取最终回执。
    Result<ReservationReceipt> result{std::nullopt, outcome, message};
    if (reservationId) {
        if (!q.prepare("SELECT 名额分配时间,取书截止时间,预约状态,关联排队ID FROM 预约信息表 "
                       "WHERE 预约ID=? AND 读者ID=? AND 书目ID=?" + lock))
            return {std::nullopt, Error::DatabaseError, "准备读取回执失败"};
        q.addBindValue(reservationId);
        q.addBindValue(readerId);
        q.addBindValue(bookId);
        if (!q.exec() || !q.next())
            return {std::nullopt, Error::DatabaseError, "读取本人回执失败"};
        receipt.reservationId = reservationId;
        receipt.allocatedAt = databaseTime(q.value(0));
        receipt.expiresAt = databaseTime(q.value(1));
        receipt.status = q.value(2).toString();
        receipt.queueId = q.value(3).toUInt();
        q.finish();
        result.data = receipt;
    }
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交预约事务失败"};
    rollback.dismiss();
    return result;
}
}
