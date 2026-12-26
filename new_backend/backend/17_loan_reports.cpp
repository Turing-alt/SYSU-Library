#include "library.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
namespace {
// 现表 DATETIME 精确到秒，首尾两天都计入。
bool validRange(const std::optional<QDate> &from, const std::optional<QDate> &through)
{
    return (!from || (from->isValid() && from->year() >= 1000 && from->year() <= 9999))
        && (!through || (through->isValid() && through->year() >= 1000 && through->year() <= 9999))
        && (!from || !through || *from <= *through);
}
}

Result<QList<LoanInfo>> LibraryService::searchLoans(const LoanFilter &filter)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    return readLoans(filter, {});
}

// 读者端只能由 getMyLoans 传入登录人的编号。全馆查询只向管理员开放。
Result<QList<LoanInfo>> LibraryService::readLoans(const LoanFilter &f, std::optional<Id> readerId)
{
    if (!current || (current->role != Role::Admin && readerId != current->id))
        return {std::nullopt, Error::Forbidden, "无权查询其他读者的借阅"};
    if (!validRange(f.from, f.through) || f.bookId == 0
        || (f.dateField != LoanDateField::Borrowed && f.dateField != LoanDateField::Returned))
        return {std::nullopt, Error::InvalidInput, "请核对日期范围、时间类型和书目编号"};
    QString sql = "SELECT l.借阅ID,c.书目ID,b.书名,l.实体书ID,l.借出时间,l.应还时间,l.实际归还时间,"
                  "l.借出渠道,l.归还渠道,l.关联预约ID,"
                  "(l.实际归还时间 IS NULL AND CURRENT_TIMESTAMP>l.应还时间),l.读者ID,r.姓名,r.学号或工号,l.续借次数 "
                  "FROM 借阅信息表 l JOIN 实体书表 c ON c.唯一条形码=l.实体书ID "
                  "JOIN 图书信息表 b ON b.书目ID=c.书目ID JOIN 读者信息表 r ON r.读者ID=l.读者ID WHERE 1=1";
    QVariantList args;
    if (readerId) { sql += " AND l.读者ID=?"; args << *readerId; }
    if (f.bookId) { sql += " AND b.书目ID=?"; args << *f.bookId; }
    if (!f.accountNo.trimmed().isEmpty()) { sql += " AND r.学号或工号=?"; args << f.accountNo.trimmed(); }
    if (!f.title.trimmed().isEmpty()) { sql += " AND INSTR(b.书名,?)>0"; args << f.title.trimmed(); }
    if (!f.barcode.trimmed().isEmpty()) { sql += " AND l.实体书ID=?"; args << f.barcode.trimmed(); }
    switch (f.scope) {
    case LoanScope::All: break;
    case LoanScope::Open: sql += " AND l.实际归还时间 IS NULL"; break;
    case LoanScope::Overdue: sql += " AND l.实际归还时间 IS NULL AND CURRENT_TIMESTAMP>l.应还时间"; break;
    case LoanScope::Returned: sql += " AND l.实际归还时间 IS NOT NULL"; break;
    default: return {std::nullopt, Error::InvalidInput, "借阅范围无效"};
    }
    if (f.borrowChannel) {
        switch (*f.borrowChannel) {
        case BorrowChannel::Kiosk: sql += " AND l.借出渠道='自助机'"; break;
        case BorrowChannel::Counter: sql += " AND l.借出渠道='柜台现场'"; break;
        case BorrowChannel::Pickup: sql += " AND l.借出渠道='预约核销'"; break;
        default: return {std::nullopt, Error::InvalidInput, "借出渠道无效"};
        }
    }
    if (f.returnChannel) {
        switch (*f.returnChannel) {
        case ReturnChannel::Kiosk: sql += " AND l.归还渠道='自助机'"; break;
        case ReturnChannel::Counter: sql += " AND l.归还渠道='柜台'"; break;
        default: return {std::nullopt, Error::InvalidInput, "归还渠道无效"};
        }
    }
    QString field = f.dateField == LoanDateField::Returned ? "l.实际归还时间" : "l.借出时间";
    if (f.from) { sql += " AND " + field + ">=?"; args << f.from->toString(Qt::ISODate); }
    if (f.through) { sql += " AND " + field + "<=?"; args << (f.through->toString(Qt::ISODate) + " 23:59:59"); }
    sql += " ORDER BY " + field + " DESC,l.借阅ID DESC";
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare(sql))
        return {std::nullopt, Error::DatabaseError, "准备查询借阅明细失败"};
    for (const auto &arg : args) q.addBindValue(arg);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询借阅明细失败"};
    QList<LoanInfo> loans;
    while (q.next()) {
        LoanInfo item{};
        item.readerId = q.value(11).toUInt();
        item.readerName = q.value(12).toString();
        item.accountNo = q.value(13).toString();
        item.renewalCount = q.value(14).toInt();
        item.loanId = q.value(0).toUInt();
        item.bookId = q.value(1).toUInt();
        item.title = q.value(2).toString();
        item.barcode = q.value(3).toString();
        item.borrowedAt = databaseTime(q.value(4));
        item.dueAt = databaseTime(q.value(5));
        item.returnedAt = databaseTime(q.value(6));
        QString source = q.value(7).toString();
        if (source == "自助机") item.borrowChannel = BorrowChannel::Kiosk;
        else if (source == "柜台现场") item.borrowChannel = BorrowChannel::Counter;
        else if (source == "预约核销") item.borrowChannel = BorrowChannel::Pickup;
        else return {std::nullopt, Error::DatabaseError, "借出渠道异常"};
        if (!q.isNull(8)) {
            QString channel = q.value(8).toString();
            if (channel == "自助机") item.returnChannel = ReturnChannel::Kiosk;
            else if (channel == "柜台") item.returnChannel = ReturnChannel::Counter;
            else return {std::nullopt, Error::DatabaseError, "归还渠道异常"};
        }
        if (!q.isNull(9)) item.reservationId = q.value(9).toUInt();
        item.overdue = q.value(10).toBool();
        loans.append(item);
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取借阅明细失败"};
    return {loans, Error::None, {}};
}

Result<QList<BookLoanCount>> LibraryService::getLoanStatistics()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.exec(
        "SELECT b.书目ID,b.书名,t.n,b.作者 FROM ("
        "SELECT c.书目ID,COUNT(*) AS n FROM 借阅信息表 l "
        "JOIN 实体书表 c ON c.唯一条形码=l.实体书ID "
        "GROUP BY c.书目ID ORDER BY n DESC,c.书目ID LIMIT 5"
        ") t JOIN 图书信息表 b ON b.书目ID=t.书目ID ORDER BY t.n DESC,b.书目ID"))
        return {std::nullopt, Error::DatabaseError, "热门借书榜暂时无法加载"};
    QList<BookLoanCount> ranking;
    while (q.next())
        ranking.append(BookLoanCount{q.value(0).toUInt(), q.value(1).toString(),
                                     q.value(2).toULongLong(), q.value(3).toString()});
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "热门借书榜读取失败"};
    return {ranking, Error::None, {}};
}

Result<LoanStatistics> LibraryService::getLoanStatistics(QDate from, QDate through)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    if (!validRange(from, through))
        return {std::nullopt, Error::InvalidInput, "请选择有效起止日期，开始日不能晚于结束日"};

    // 同一条查询获取三个统计范围，避免借还过程中多次查询得到不同快照。
    // 第一行统计归还，第二行统计当前未还，之后每行对应一个有借出记录的书目。
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare(
        "SELECT 0 AS kind,0 AS bid,NULL AS book_title,COUNT(*) AS n,"
        "COUNT(CASE WHEN 归还渠道='自助机' THEN 1 END) AS x,"
        "COUNT(CASE WHEN 归还渠道='柜台' THEN 1 END) AS y,0 AS z "
        "FROM 借阅信息表 WHERE 实际归还时间 BETWEEN ? AND ? "
        "UNION ALL SELECT 1,0,NULL,COUNT(*),COUNT(CASE WHEN CURRENT_TIMESTAMP>应还时间 THEN 1 END),0,0 "
        "FROM 借阅信息表 WHERE 实际归还时间 IS NULL "
        "UNION ALL SELECT 2,b.书目ID,b.书名,COUNT(*),"
        "COUNT(CASE WHEN l.借出渠道='自助机' THEN 1 END),"
        "COUNT(CASE WHEN l.借出渠道='柜台现场' THEN 1 END),"
        "COUNT(CASE WHEN l.借出渠道='预约核销' THEN 1 END) "
        "FROM 借阅信息表 l JOIN 实体书表 c ON c.唯一条形码=l.实体书ID "
        "JOIN 图书信息表 b ON b.书目ID=c.书目ID WHERE l.借出时间 BETWEEN ? AND ? "
        "GROUP BY b.书目ID,b.书名 ORDER BY kind,n DESC,bid"))
        return {std::nullopt, Error::DatabaseError, "准备借阅统计失败"};
    for (int i = 0; i < 2; ++i) {
        q.addBindValue(from.toString(Qt::ISODate));
        q.addBindValue(through.toString(Qt::ISODate) + " 23:59:59");
    }
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询借阅统计失败"};
    LoanStatistics result;
    result.from = from;
    result.through = through;
    while (q.next()) {
        quint64 count = q.value(3).toULongLong();
        switch (q.value(0).toInt()) {
        case 0:
            result.returned = count;
            result.kioskReturned = q.value(4).toULongLong();
            result.counterReturned = q.value(5).toULongLong();
            break;
        case 1:
            result.open = count;
            result.overdue = q.value(4).toULongLong();
            break;
        case 2:
            result.borrowed += count;
            result.kioskBorrowed += q.value(4).toULongLong();
            result.counterBorrowed += q.value(5).toULongLong();
            result.pickupBorrowed += q.value(6).toULongLong();
            result.ranking.append(BookLoanCount{q.value(1).toUInt(), q.value(2).toString(), count});
            break;
        }
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取借阅统计失败"};
    return {result, Error::None, {}};
}
}
