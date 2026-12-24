#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 先定位书目，开启事务后按书目、实体书的顺序重新核对。成功时由借出或归还函数结束事务。
Result<CopyInfo> LibraryService::lockLoanCopy(const QString &barcode)
{
    CopyInfo copy;
    copy.barcode = barcode.trimmed();
    if (copy.barcode.isEmpty() || copy.barcode.size() > 50)
        return {std::nullopt, Error::InvalidInput, "请检查实体书条码"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QSqlQuery lookup(db);
    if (!lookup.prepare("SELECT 书目ID FROM 实体书表 WHERE 唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备查询条码失败"};
    lookup.addBindValue(copy.barcode);
    if (!lookup.exec())
        return {std::nullopt, Error::DatabaseError, "查询条码失败"};
    if (!lookup.next()) {
        if (lookup.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取条码失败"};
        return {std::nullopt, Error::NotFound, "未找到实体书"};
    }
    copy.bookId = lookup.value(0).toUInt();
    lookup.finish();
    if (!db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启借还事务失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书名 FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备锁定书目失败"};
    q.addBindValue(copy.bookId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "无法锁定书目"};
    copy.title = q.value(0).toString();
    q.finish();
    if (!q.prepare("SELECT 状态 FROM 实体书表 WHERE 书目ID=? AND 唯一条形码=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备核对副本失败"};
    q.addBindValue(copy.bookId);
    q.addBindValue(copy.barcode);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "无法核对副本，请刷新"};
    copy.status = q.value(0).toString();
    rollback.dismiss();
    return {copy, Error::None, {}};
}

// 正式借出时在事务内先锁读者，再统计未还记录，防止两笔借阅同时使用最后一个额度。
Result<BorrowEligibility> LibraryService::checkBorrowEligibility(Id readerId)
{
    auto reader = readReaderStatus(readerId);
    if (!reader.data)
        return {std::nullopt, reader.code, reader.message};
    if (reader.data->restriction != Error::None)
        return {std::nullopt, reader.data->restriction, reader.data->reason};
    return {static_cast<const BorrowEligibility &>(*reader.data), Error::None, {}};
}

// 柜台即使查到停用、禁借或借满的读者，也要显示其姓名、额度和原因。
Result<CounterReader> LibraryService::readReaderStatus(Id readerId)
{
    if (!readerId)
        return {std::nullopt, Error::InvalidInput, "读者编号无效"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 姓名,读者类型,账号状态,学号或工号 FROM 读者信息表 WHERE 读者ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备核对读者失败"};
    q.addBindValue(readerId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询读者失败"};
    if (!q.next()) {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取读者失败"};
        return {std::nullopt, Error::NotFound, "未找到读者"};
    }
    CounterReader info;
    info.readerId = readerId;
    info.accountStatus = q.value(2).toString();
    info.readerName = q.value(0).toString();
    info.readerType = q.value(1).toString();
    info.accountNo = q.value(3).toString();
    if (info.readerType == "学生") {
        info.limit = studentLimit;
        info.days = 30;
    } else if (info.readerType == "教职工") {
        info.limit = staffLimit;
        info.days = 60;
    } else {
        return {std::nullopt, Error::Forbidden, "未配置该读者类型的借阅规则"};
    }
    q.finish();
    // 迟还仍保留禁借。已获管理员解封的借阅不再触发，其他逾期仍单独判断。
    if (!q.prepare("SELECT COUNT(CASE WHEN l.实际归还时间 IS NULL THEN 1 END), "
                   "COUNT(CASE WHEN u.借阅ID IS NULL AND COALESCE(l.实际归还时间,CURRENT_TIMESTAMP)>l.应还时间 "
                   "THEN 1 END) FROM 借阅信息表 l LEFT JOIN 逾期解封表 u ON u.借阅ID=l.借阅ID WHERE l.读者ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备统计在借数失败"};
    q.addBindValue(readerId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "统计在借数失败"};
    info.borrowed = q.value(0).toInt();
    info.unresolvedOverdue = q.value(1).toInt();
    if (info.accountStatus != "正常") {
        info.restriction = Error::Forbidden;
        info.reason = "账号已停用，不能借书";
    } else if (info.unresolvedOverdue > 0) {
        info.restriction = Error::BorrowRestricted;
        info.reason = "有逾期借阅尚未解封，请联系管理员。仍可还书";
    } else if (info.borrowed >= info.limit) {
        info.restriction = Error::LimitReached;
        info.reason = QString("当前在借 %1 册，已达到 %2 册上限").arg(info.borrowed).arg(info.limit);
    }
    return {info, Error::None, {}};
}

Result<LoanInfo> LibraryService::createLoan(Id readerId, const QString &barcode, BorrowChannel channel,
                                            std::optional<Id> reservationId, std::optional<Id> expectedBookId,
                                            const QString &expectedAccountNo)
{
    bool pickup = channel == BorrowChannel::Pickup;
    if (channel != BorrowChannel::Kiosk && (!current || current->role != Role::Admin))
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    if ((pickup && !reservationId) || (reservationId && !*reservationId)
        || (channel == BorrowChannel::Counter && reservationId)
        || (expectedBookId && !*expectedBookId) || waitlistPickupHours < 1)
        return {std::nullopt, Error::InvalidInput, "请检查办理渠道、书目编号及预约编号"};
    auto locked = lockLoanCopy(barcode);
    if (!locked.data)
        return {std::nullopt, locked.code, locked.message};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    const auto &copy = *locked.data;
    if (expectedBookId && copy.bookId != *expectedBookId)
        return {std::nullopt, Error::Mismatch, "条码与当前书目不符"};
    auto policy = checkBorrowEligibility(readerId);
    if (!policy.data)
        return {std::nullopt, policy.code, policy.message};
    if (!expectedAccountNo.isEmpty() && policy.data->accountNo != expectedAccountNo)
        return {std::nullopt, Error::Mismatch, "学号或工号已变化，请重新核对"};

    auto expired = processExpiredReservations(copy.bookId);
    if (!expired.data)
        return {std::nullopt, expired.code, expired.message};
    auto allocated = allocateWaitlist(copy.bookId);
    if (!allocated.data)
        return {std::nullopt, allocated.code, allocated.message};

    QSqlQuery q(db);
    Error reason = Error::None;
    QString message;
    // 在同一个事务中，先让队首取得名额，再检查本次扫码的读者是否正好是持有人。
    if (channel == BorrowChannel::Counter || channel == BorrowChannel::Kiosk) {
        QString lock = " FOR UPDATE";
        if (!q.prepare("SELECT 预约ID FROM 预约信息表 WHERE 读者ID=? AND 书目ID=? "
                       "AND 预约状态='待取书' AND 取书截止时间>CURRENT_TIMESTAMP" + lock))
            return {std::nullopt, Error::DatabaseError, "准备匹配本人预约失败"};
        q.addBindValue(readerId);
        q.addBindValue(copy.bookId);
        if (!q.exec())
            return {std::nullopt, Error::DatabaseError, "查询本人预约失败"};
        std::optional<Id> matched;
        if (q.next()) {
            matched = q.value(0).toUInt();
        } else if (q.lastError().isValid()) {
            return {std::nullopt, Error::DatabaseError, "读取本人预约失败"};
        }
        q.finish();
        // 自助机旧预览不能核销另一份预约，也不能在原预约失效后悄悄改为现场借出。
        if (channel == BorrowChannel::Kiosk && reservationId && reservationId != matched) {
            reason = Error::ReservationChanged;
            message = "原预约状态已变化，请重新预览借书";
        } else if (matched) {
            reservationId = matched;
            channel = BorrowChannel::Pickup;
            pickup = true;
        }
    }
    if (!pickup && reason == Error::None) {
        auto capacity = requireCapacity(readerId);
        if (!capacity.data) return {std::nullopt, capacity.code, capacity.message};
    }
    if (pickup) {
        QString lock = " FOR UPDATE";
        if (!q.prepare("SELECT 读者ID,书目ID,预约状态 FROM 预约信息表 WHERE 预约ID=?" + lock))
            return {std::nullopt, Error::DatabaseError, "准备查询预约失败"};
        q.addBindValue(*reservationId);
        if (!q.exec())
            return {std::nullopt, Error::DatabaseError, "查询预约失败"};
        if (!q.next()) {
            if (q.lastError().isValid())
                return {std::nullopt, Error::DatabaseError, "读取预约失败"};
            return {std::nullopt, Error::NotFound, "未找到预约"};
        }
        if (q.value(0).toUInt() != readerId || q.value(1).toUInt() != copy.bookId)
            return {std::nullopt, Error::Mismatch, "预约与读者或书目不符"};
        QString status = q.value(2).toString();
        q.finish();
        if (status != "待取书") {
            reason = status == "已过期" ? Error::ReservationExpired : Error::AlreadyProcessed;
            message = "预约" + status;
        }
    }
    if (reason == Error::None && copy.status != "在架") {
        reason = Error::CopyUnavailable;
        message = "该册当前为" + copy.status + "，不能借出";
    }
    if (reason == Error::None && pickup) {
        if (!q.prepare("UPDATE 预约信息表 SET 预约状态='已取书' WHERE 预约ID=? AND 预约状态='待取书' "
                       "AND 取书截止时间>CURRENT_TIMESTAMP"))
            return {std::nullopt, Error::DatabaseError, "准备核销失败"};
        q.addBindValue(*reservationId);
        if (!q.exec())
            return {std::nullopt, Error::DatabaseError, "核销失败"};
        if (q.numRowsAffected() != 1) {
            // 核对期间恰好到期，重新释放并递补。
            auto late = processExpiredReservations(copy.bookId);
            if (!late.data) return {std::nullopt, late.code, late.message};
            auto next = allocateWaitlist(copy.bookId);
            if (!next.data) return {std::nullopt, next.code, next.message};
            reason = Error::ReservationExpired;
            message = "预约已过期";
        }
    }
    if (reason == Error::None) {
        QString sql = pickup
            ? "UPDATE 图书信息表 SET 被预订数=被预订数-1,已借出数=已借出数+1 WHERE 书目ID=? AND 被预订数>0"
            : "UPDATE 图书信息表 SET 可借出数=可借出数-1,已借出数=已借出数+1 WHERE 书目ID=? AND 可借出数>0";
        if (!q.prepare(sql))
            return {std::nullopt, Error::DatabaseError, "准备扣减名额失败"};
        q.addBindValue(copy.bookId);
        if (!q.exec())
            return {std::nullopt, Error::DatabaseError, "更新借出库存失败"};
        if (q.numRowsAffected() != 1) {
            if (pickup)
                return {std::nullopt, Error::DatabaseError, "预约与被预订数不一致"};
            reason = Error::NoStock;
            message = "没有可直接借出的名额，请核对预约";
        }
    }
    // 此处业务拒绝时尚未借出，只提交到期处理和排队递补。
    if (reason != Error::None) {
        if (!db.commit())
            return {std::nullopt, Error::DatabaseError, "提交名额刷新失败"};
        rollback.dismiss();
        return {std::nullopt, reason, message};
    }
    if (!q.prepare("UPDATE 实体书表 SET 状态='已借出',该状态时间=CURRENT_TIMESTAMP "
                   "WHERE 唯一条形码=? AND 状态='在架'"))
        return {std::nullopt, Error::DatabaseError, "准备借出副本失败"};
    q.addBindValue(copy.barcode);
    if (!q.exec() || q.numRowsAffected() != 1)
        return {std::nullopt, Error::DatabaseError, "借出副本失败"};
    QString due = "DATE_ADD(CURRENT_TIMESTAMP, INTERVAL ? DAY)";
    QString source = pickup ? "预约核销" : channel == BorrowChannel::Kiosk ? "自助机" : "柜台现场";
    if (!q.prepare("INSERT INTO 借阅信息表 (读者ID,实体书ID,应还时间,借出渠道,关联预约ID) "
                   "VALUES (?,?," + due + ",?,?)"))
        return {std::nullopt, Error::DatabaseError, "准备写入借阅失败"};
    q.addBindValue(readerId);
    q.addBindValue(copy.barcode);
    q.addBindValue(policy.data->days);
    q.addBindValue(source);
    q.addBindValue(reservationId ? QVariant(*reservationId) : QVariant());
    if (!q.exec() || !q.lastInsertId().toUInt())
        return {std::nullopt, Error::DatabaseError, "登记借阅失败，请核对是否重复借出"};
    LoanInfo loan{};
    loan.loanId = q.lastInsertId().toUInt();
    loan.bookId = copy.bookId;
    loan.title = copy.title;
    loan.barcode = copy.barcode;
    loan.readerId = readerId;
    loan.readerName = policy.data->readerName;
    loan.accountNo = policy.data->accountNo;
    loan.borrowChannel = channel;
    loan.reservationId = reservationId;
    if (!q.prepare("SELECT 借出时间,应还时间 FROM 借阅信息表 WHERE 借阅ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备读取借阅回执失败"};
    q.addBindValue(loan.loanId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "读取借阅回执失败"};
    loan.borrowedAt = databaseTime(q.value(0));
    loan.dueAt = databaseTime(q.value(1));
    q.finish();
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交借出失败"};
    rollback.dismiss();
    return {loan, Error::None, {}};
}

Result<ReturnReceipt> LibraryService::completeReturn(const QString &barcode, ReturnChannel channel,
                                                     std::optional<Id> expectedReaderId, std::optional<Id> expectedLoanId,
                                                     const QString &expectedAccountNo)
{
    if (channel == ReturnChannel::Counter && (!current || current->role != Role::Admin))
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    if ((channel == ReturnChannel::Kiosk && !expectedReaderId.value_or(0))
        || (channel == ReturnChannel::Counter && !expectedLoanId.value_or(0)))
        return {std::nullopt, Error::InvalidInput, "自助归还需读者编号，柜台归还需原借阅编号"};
    auto locked = lockLoanCopy(barcode);
    if (!locked.data)
        return {std::nullopt, locked.code, locked.message};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    const auto &copy = *locked.data;
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    // 还书只核对身份，不检查停用、额度或禁借。
    if (!expectedAccountNo.isEmpty()) {
        if (!q.prepare("SELECT 学号或工号 FROM 读者信息表 WHERE 读者ID=?" + lock))
            return {std::nullopt, Error::DatabaseError, "准备核对读者身份失败"};
        q.addBindValue(expectedReaderId.value_or(0));
        if (!q.exec() || !q.next())
            return {std::nullopt, Error::DatabaseError, "核对读者身份失败"};
        if (q.value(0).toString() != expectedAccountNo)
            return {std::nullopt, Error::Mismatch, "读者身份已变化，请重新预览"};
        q.finish();
    }
    if (!q.prepare("SELECT 借阅ID,读者ID FROM 借阅信息表 WHERE 实体书ID=? AND 实际归还时间 IS NULL" + lock))
        return {std::nullopt, Error::DatabaseError, "准备查询在借记录失败"};
    q.addBindValue(copy.barcode);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询在借记录失败"};
    if (!q.next()) {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取在借记录失败"};
        return {std::nullopt, Error::AlreadyProcessed, "没有该册的未还借阅"};
    }
    Id loanId = q.value(0).toUInt();
    Id readerId = q.value(1).toUInt();
    q.finish();
    if ((expectedLoanId && *expectedLoanId != loanId) || (expectedReaderId && *expectedReaderId != readerId))
        return {std::nullopt, Error::Mismatch, "借阅记录不匹配，请重新核对"};
    if (copy.status != "已借出")
        return {std::nullopt, Error::CopyUnavailable, "实体书状态与借阅记录不一致"};

    if (!q.prepare("UPDATE 借阅信息表 SET 实际归还时间=CURRENT_TIMESTAMP,归还渠道=? "
                   "WHERE 借阅ID=? AND 实际归还时间 IS NULL"))
        return {std::nullopt, Error::DatabaseError, "准备归还失败"};
    q.addBindValue(channel == ReturnChannel::Kiosk ? "自助机" : "柜台");
    q.addBindValue(loanId);
    if (!q.exec() || q.numRowsAffected() != 1)
        return {std::nullopt, Error::DatabaseError, "结清借阅失败"};
    if (!q.prepare("UPDATE 实体书表 SET 状态='待上架',该状态时间=CURRENT_TIMESTAMP "
                   "WHERE 唯一条形码=? AND 状态='已借出'"))
        return {std::nullopt, Error::DatabaseError, "准备修改副本失败"};
    q.addBindValue(copy.barcode);
    if (!q.exec() || q.numRowsAffected() != 1)
        return {std::nullopt, Error::DatabaseError, "更新归还状态失败"};
    if (!q.prepare("UPDATE 图书信息表 SET 已借出数=已借出数-1,未上架数=未上架数+1 "
                   "WHERE 书目ID=? AND 已借出数>0"))
        return {std::nullopt, Error::DatabaseError, "准备更新归还库存失败"};
    q.addBindValue(copy.bookId);
    if (!q.exec() || q.numRowsAffected() != 1)
        return {std::nullopt, Error::DatabaseError, "请核对已借出数"};
    if (!q.prepare("SELECT b.*,l.实际归还时间 FROM 图书信息表 b JOIN 实体书表 c ON b.书目ID=c.书目ID "
                   "JOIN 借阅信息表 l ON l.实体书ID=c.唯一条形码 WHERE l.借阅ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备读取归还回执失败"};
    q.addBindValue(loanId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "读取归还回执失败"};
    ReturnReceipt receipt{};
    receipt.loanId = loanId;
    receipt.barcode = copy.barcode;
    receipt.copyStatus = "待上架";
    receipt.returnChannel = channel;
    receipt.returnedAt = databaseTime(q.value("实际归还时间"));
    receipt.inventory = readBookCard(q).inventory;
    q.finish();
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交归还失败"};
    rollback.dismiss();
    return {receipt, Error::None, {}};
}

// 只解除当前已经逾期的借阅。未还清也可解封，不改变借阅、应还时间或账号状态。
Result<qint64> LibraryService::liftBorrowRestriction(Id readerId)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "仅管理员可以解除禁借"};
    if (!readerId)
        return {std::nullopt, Error::InvalidInput, "读者编号无效"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启解封事务失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 读者ID FROM 读者信息表 WHERE 读者ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备核对读者失败"};
    q.addBindValue(readerId);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "核对读者失败"};
    if (!q.isValid())
        return {std::nullopt, Error::NotFound, "未找到读者"};
    q.finish();
    if (!q.prepare("INSERT INTO 逾期解封表 (借阅ID,管理员ID) "
                   "SELECT l.借阅ID,? FROM 借阅信息表 l LEFT JOIN 逾期解封表 u ON u.借阅ID=l.借阅ID "
                   "WHERE l.读者ID=? AND u.借阅ID IS NULL "
                   "AND COALESCE(l.实际归还时间,CURRENT_TIMESTAMP)>l.应还时间"))
        return {std::nullopt, Error::DatabaseError, "准备解封失败"};
    q.addBindValue(current->id);
    q.addBindValue(readerId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "保存解封记录失败"};
    qint64 count = q.numRowsAffected();
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交解封失败"};
    rollback.dismiss();
    return {count, Error::None, {}};
}

Result<LoanInfo> LibraryService::borrowAtCounter(const QString &accountNo, const QString &barcode,
                                                  std::optional<Id> expectedBookId,
                                                  std::optional<Id> expectedReservationId)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    auto reader = lookupReaderAccount(accountNo);
    if (!reader.data)
        return {std::nullopt, reader.code, reader.message};
    // 指定回执时走事务内的精确核销分支，不允许回退到现场借出或匹配另一份预约。
    const auto channel = expectedReservationId ? BorrowChannel::Pickup : BorrowChannel::Counter;
    return createLoan(reader.data->readerId, barcode, channel, expectedReservationId,
                      expectedBookId, reader.data->accountNo);
}
}
