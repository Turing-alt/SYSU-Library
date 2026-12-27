#include "library.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 前端从原确认行传回借阅 ID，不能用条码重新查到的新编号代替。
Result<ReturnReceipt> LibraryService::returnAtCounter(const QString &barcode, Id expectedLoanId)
{
    return completeReturn(barcode, ReturnChannel::Counter, std::nullopt, expectedLoanId);
}

// 预约编号来自待取列表，仅查看详情。实际借出由 borrowAtCounter 自动匹配。
Result<ReservationDetail> LibraryService::getReservationDetail(Id reservationId)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    if (!reservationId)
        return {std::nullopt, Error::InvalidInput, "预约编号无效"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QSqlQuery q(db);
    if (!q.prepare("SELECT r.书目ID,b.书名,r.读者ID,u.姓名,u.学号或工号,r.名额分配时间,"
                   "r.取书截止时间,r.关联排队ID,CASE WHEN r.预约状态='待取书' AND "
                   "r.取书截止时间<=CURRENT_TIMESTAMP THEN '已过期' ELSE r.预约状态 END "
                   "FROM 预约信息表 r JOIN 图书信息表 b ON b.书目ID=r.书目ID "
                   "JOIN 读者信息表 u ON u.读者ID=r.读者ID WHERE r.预约ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备查询预约详情失败"};
    q.addBindValue(reservationId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询预约详情失败"};
    if (!q.next()) {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取预约详情失败"};
        return {std::nullopt, Error::NotFound, "未找到预约"};
    }
    ReservationDetail detail{};
    detail.reservationId = reservationId;
    detail.bookId = q.value(0).toUInt();
    detail.title = q.value(1).toString();
    detail.readerId = q.value(2).toUInt();
    detail.readerName = q.value(3).toString();
    detail.accountNo = q.value(4).toString();
    detail.allocatedAt = databaseTime(q.value(5));
    detail.expiresAt = databaseTime(q.value(6));
    detail.queueId = q.value(7).toUInt();
    detail.status = q.value(8).toString();
    return {detail, Error::None, {}};
}
}
