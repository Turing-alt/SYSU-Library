#include "library.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 只显示本人尚未归还的借阅。预览不结清记录，也不受禁借状态影响。
Result<LoanInfo> LibraryService::previewKioskReturn(const QString &accountNo, const QString &barcode)
{
    auto reader = findKioskReader(accountNo);
    if (!reader.data)
        return {std::nullopt, reader.code, reader.message};
    auto result = readOpenLoan(barcode, reader.data->readerId);
    if (result.data) {
        const auto &loan = *result.data;
        pendingKiosk = KioskConfirmation{reader.data->accountNo, loan.barcode, loan.readerId, loan.bookId, loan.loanId};
    }
    return result;
}

// 柜台和自助机读取同一笔在借记录。自助机传入本人的 ID，核对后才返回明细。
Result<LoanInfo> LibraryService::readOpenLoan(const QString &barcode, std::optional<Id> expectedReaderId)
{
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QString code = barcode.trimmed();
    if (code.isEmpty() || code.size() > 50)
        return {std::nullopt, Error::InvalidInput, "请核对实体书条码"};
    QSqlQuery q(db);
    if (!q.prepare("SELECT c.书目ID,b.书名,c.状态,l.借阅ID,l.读者ID,l.借出时间,l.应还时间,"
                   "l.借出渠道,l.关联预约ID,(CURRENT_TIMESTAMP>l.应还时间),r.姓名,l.续借次数,r.学号或工号 "
                   "FROM 实体书表 c JOIN 图书信息表 b ON b.书目ID=c.书目ID "
                   "LEFT JOIN 借阅信息表 l ON l.实体书ID=c.唯一条形码 AND l.实际归还时间 IS NULL "
                   "LEFT JOIN 读者信息表 r ON r.读者ID=l.读者ID WHERE c.唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备还书预览失败"};
    q.addBindValue(code);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询还书预览失败"};
    if (!q.next()) {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取还书预览失败"};
        return {std::nullopt, Error::NotFound, "未找到实体书，请核对条码"};
    }
    if (q.isNull(3))
        return {std::nullopt, Error::AlreadyProcessed, "没有该册的未还借阅"};
    if (expectedReaderId && q.value(4).toUInt() != *expectedReaderId)
        return {std::nullopt, Error::Mismatch, "学号或工号与借阅记录不匹配，请重新核对"};
    if (q.value(2).toString() != "已借出")
        return {std::nullopt, Error::CopyUnavailable, "实体书状态异常，请到柜台办理"};

    LoanInfo loan{};
    loan.bookId = q.value(0).toUInt();
    loan.title = q.value(1).toString();
    loan.barcode = code;
    loan.loanId = q.value(3).toUInt();
    loan.readerId = q.value(4).toUInt();
    loan.readerName = q.value(10).toString();
    loan.accountNo = q.value(12).toString();
    loan.renewalCount = q.value(11).toInt();
    loan.borrowedAt = databaseTime(q.value(5));
    loan.dueAt = databaseTime(q.value(6));
    QString channel = q.value(7).toString();
    if (channel == "自助机") loan.borrowChannel = BorrowChannel::Kiosk;
    else if (channel == "柜台现场") loan.borrowChannel = BorrowChannel::Counter;
    else if (channel == "预约核销") loan.borrowChannel = BorrowChannel::Pickup;
    else return {std::nullopt, Error::DatabaseError, "借出渠道异常，请到柜台办理"};
    if (!q.isNull(8))
        loan.reservationId = q.value(8).toUInt();
    loan.overdue = q.value(9).toBool();
    return {loan, Error::None, {}};
}

Result<ReturnReceipt> LibraryService::returnAtKiosk(const QString &accountNo, const QString &barcode)
{
    auto preview = pendingKiosk;
    clearKioskPreview();
    if (!preview || !preview->loanId)
        return {std::nullopt, Error::PreviewRequired, "请先预览本人的待还借阅"};
    if (preview->accountNo != accountNo.trimmed() || preview->barcode != barcode.trimmed())
        return {std::nullopt, Error::Mismatch, "读者账号或条码与预览不符，请重新预览"};
    return completeReturn(preview->barcode, ReturnChannel::Kiosk, preview->readerId,
                          preview->loanId, preview->accountNo);
}
}
