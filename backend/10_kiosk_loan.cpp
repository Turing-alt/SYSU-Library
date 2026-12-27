#include "library.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 模拟刷校园卡。学号或工号按字符串查找，保留前导零，不改变读者端或管理员端的登录身份。
Result<ReaderIdentity> LibraryService::findKioskReader(const QString &accountNo)
{
    clearKioskPreview();
    return lookupReaderAccount(accountNo);
}

// 柜台和自助机都只查学号或工号，不把纯数字输入解释为数据库主键。
Result<ReaderIdentity> LibraryService::lookupReaderAccount(const QString &accountNo)
{
    QString number = accountNo.trimmed();
    if (number.isEmpty() || number.size() > 32)
        return {std::nullopt, Error::InvalidInput, "请核对学号或工号"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QSqlQuery q(db);
    if (!q.prepare("SELECT 读者ID,姓名,读者类型,账号状态 FROM 读者信息表 WHERE 学号或工号=?"))
        return {std::nullopt, Error::DatabaseError, "准备查询学号或工号失败"};
    q.addBindValue(number);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询学号或工号失败"};
    if (!q.next()) {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取学号或工号失败"};
        return {std::nullopt, Error::NotFound, "未找到读者，请核对学号或工号"};
    }
    ReaderIdentity reader{q.value(0).toUInt(), number, q.value(1).toString(),
                          q.value(3).toString(), q.value(2).toString()};
    // 保留账号状态，归还不依赖借阅资格。
    return {reader, Error::None, {}};
}

// 先递补到期名额，再查扫码读者是否已取得预约。预览本身不办理借出。
Result<KioskLoanPreview> LibraryService::previewKioskLoan(const QString &accountNo, const QString &barcode)
{
    auto reader = findKioskReader(accountNo);
    if (!reader.data)
        return {std::nullopt, reader.code, reader.message};
    QString code = barcode.trimmed();
    if (code.isEmpty() || code.size() > 50)
        return {std::nullopt, Error::InvalidInput, "请核对实体书条码"};
    auto policy = checkBorrowEligibility(reader.data->readerId);
    if (!policy.data)
        return {std::nullopt, policy.code, policy.message};

    QSqlQuery q(db);
    if (!q.prepare("SELECT 书目ID FROM 实体书表 WHERE 唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备核对条码失败"};
    q.addBindValue(code);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "核对条码失败"};
    if (!q.isValid()) return {std::nullopt, Error::NotFound, "未找到实体书，请核对条码"};
    Id bookId = q.value(0).toUInt();
    q.finish();
    auto refreshed = refreshBookReservations(bookId);
    if (!refreshed.data) return {std::nullopt, refreshed.code, refreshed.message};
    if (!q.prepare("SELECT b.书目ID,b.书名,c.状态,b.可借出数,"
                   "(SELECT 预约ID FROM 预约信息表 WHERE 书目ID=b.书目ID AND 读者ID=? "
                   "AND 预约状态='待取书' AND 取书截止时间>CURRENT_TIMESTAMP),"
                   "(SELECT COUNT(*) FROM 排队信息表 w JOIN 读者信息表 u ON u.读者ID=w.读者ID "
                   "WHERE w.书目ID=b.书目ID AND w.排队状态='排队中' AND " + eligibleWaiterSql + ") "
                   "FROM 实体书表 c JOIN 图书信息表 b ON b.书目ID=c.书目ID WHERE c.唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备借书预览失败"};
    q.addBindValue(reader.data->readerId);
    q.addBindValue(code);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询借书预览失败"};
    if (!q.next()) {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取借书预览失败"};
        return {std::nullopt, Error::NotFound, "未找到实体书，请核对条码"};
    }
    KioskLoanPreview preview;
    preview.reader = *reader.data;
    preview.bookId = q.value(0).toUInt();
    preview.title = q.value(1).toString();
    preview.barcode = code;
    preview.copyStatus = q.value(2).toString();
    preview.borrowed = policy.data->borrowed;
    preview.limit = policy.data->limit;
    preview.days = policy.data->days;
    if (!q.isNull(4))
        preview.reservationId = q.value(4).toUInt();
    if (preview.copyStatus != "在架")
        return {preview, Error::CopyUnavailable, "该册当前为" + preview.copyStatus + "，不能借出"};
    // 本人已有名额时，不要求另有一册可现场借出。
    if (!preview.reservationId && q.value(3).toLongLong() <= q.value(5).toLongLong())
        return {preview, Error::NoStock, "名额已被预约或需优先递补，暂无可借名额"};

    preview.canBorrow = true;
    pendingKiosk = KioskConfirmation{reader.data->accountNo, code, reader.data->readerId,
                                     preview.bookId, {}, preview.reservationId};
    return {preview, Error::None, {}};
}

// 一次确认消耗一次预览。换学号或工号、换条码或办理失败后都需要重新预览。
Result<LoanInfo> LibraryService::borrowAtKiosk(const QString &accountNo, const QString &barcode)
{
    auto preview = pendingKiosk;
    clearKioskPreview();
    if (!preview || preview->loanId)
        return {std::nullopt, Error::PreviewRequired, "请先核对学号或工号和条码，预览借书信息"};
    if (preview->accountNo != accountNo.trimmed() || preview->barcode != barcode.trimmed())
        return {std::nullopt, Error::Mismatch, "读者账号或条码与预览不符，请重新预览"};
    return createLoan(preview->readerId, preview->barcode, BorrowChannel::Kiosk,
                      preview->reservationId, preview->bookId, preview->accountNo);
}
}
