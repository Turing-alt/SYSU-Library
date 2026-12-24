#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
Result<CirculationBooks> LibraryService::findCirculationBooks(const QString &keyword, int page, int pageSize)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    QString term = keyword.trimmed();
    if (page < 1 || pageSize < 1)
        return {std::nullopt, Error::InvalidInput, "页码和每页条数必须大于零"};
    if (term.isEmpty())
        return {std::nullopt, Error::InvalidInput, "请输入书名、书目编号或条码"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};

    // 扫到唯一条码时不混入同名或同编号的其他书，保留实物条码。
    QSqlQuery q(db);
    if (!q.prepare("SELECT b.* FROM 实体书表 c JOIN 图书信息表 b ON b.书目ID=c.书目ID WHERE c.唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备扫描条码失败"};
    q.addBindValue(term);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询条码失败"};
    CirculationBooks result;
    if (q.next()) {
        result.books.append(readBookCard(q));
        result.matchedBarcode = term;
        result.total = 1;
    } else {
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取条码失败"};
        q.finish();
        auto candidates = searchBooks(term, page, pageSize);
        if (!candidates.data)
            return {std::nullopt, candidates.code, candidates.message};
        result.books = candidates.data->items;
        result.total = candidates.data->total;
    }
    return {result, Error::None, result.total == 0 ? "未找到图书，请核对输入" : ""};
}

Result<CounterReader> LibraryService::findCounterReader(const QString &accountNo)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    auto identity = lookupReaderAccount(accountNo);
    if (!identity.data)
        return {std::nullopt, identity.code, identity.message};
    auto reader = readReaderStatus(identity.data->readerId);
    if (reader.data && reader.data->accountNo != identity.data->accountNo)
        return {std::nullopt, Error::Mismatch, "账号已变化，请重新查询"};
    return reader;
}

Result<LoanInfo> LibraryService::findOpenLoanByBarcode(const QString &barcode)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    return readOpenLoan(barcode, std::nullopt);
}

Result<DeskPage> LibraryService::getCirculationDesk(Id bookId, std::optional<QString> barcode,
                                                    DeskTab tab, int page, int pageSize)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    if (barcode) *barcode = barcode->trimmed();
    if (!bookId || page < 1 || pageSize < 1 || waitlistPickupHours < 1
        || (barcode && (barcode->isEmpty() || barcode->size() > 50))
        || (tab != DeskTab::Checkout && tab != DeskTab::Checkin && tab != DeskTab::Overdue))
        return {std::nullopt, Error::InvalidInput, "请核对书目、条码、标签和分页参数"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启柜台查询失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书目ID FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备核对书目失败"};
    q.addBindValue(bookId);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "查询书目失败"};
    if (!q.isValid())
        return {std::nullopt, Error::NotFound, "未找到书目"};
    q.finish();

    DeskPage desk;
    desk.barcode = barcode;
    desk.tab = tab;
    desk.page = page;
    desk.pageSize = pageSize;
    if (barcode) {
        if (!q.prepare("SELECT 状态 FROM 实体书表 WHERE 唯一条形码=? AND 书目ID=?" + lock))
            return {std::nullopt, Error::DatabaseError, "准备核对条码失败"};
        q.addBindValue(*barcode);
        q.addBindValue(bookId);
        if (!q.exec() || (!q.next() && q.lastError().isValid()))
            return {std::nullopt, Error::DatabaseError, "读取副本失败"};
        if (!q.isValid())
            return {std::nullopt, Error::Mismatch, "条码与所选书目不符"};
        if (q.value(0).toString() != "在架")
            desk.reason = "所扫副本当前为" + q.value(0).toString();
        q.finish();
    }

    // 只刷新当前书目的过期名额和递补。三个总数和当前页使用同一个数据库时刻。
    auto expired = processExpiredReservations(bookId);
    if (!expired.data) return {std::nullopt, expired.code, expired.message};
    auto allocated = allocateWaitlist(bookId);
    if (!allocated.data) return {std::nullopt, allocated.code, allocated.message};
    if (!q.prepare("SELECT b.*,CAST(CURRENT_TIMESTAMP AS CHAR) AS 查询时间 FROM 图书信息表 b WHERE 书目ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备读取库存失败"};
    q.addBindValue(bookId);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "读取柜台库存失败"};
    desk.book = readBookCard(q);
    QString now = q.value("查询时间").toString();
    q.finish();
    if (desk.reason.isEmpty() && !desk.book.inventory.available)
        desk.reason = "暂无现场借出名额，有待取预约时请核对持有人";
    desk.canBorrowOnsite = desk.reason.isEmpty();

    // 待取记录属于书目。只有在借和逾期记录可以按实体条码筛选。
    const QString holds = " FROM 预约信息表 r JOIN 读者信息表 u ON u.读者ID=r.读者ID "
                          "WHERE r.书目ID=? AND r.预约状态='待取书' AND r.取书截止时间>?";
    QString loans = " FROM 借阅信息表 l JOIN 实体书表 c ON c.唯一条形码=l.实体书ID "
                    "JOIN 读者信息表 u ON u.读者ID=l.读者ID WHERE c.书目ID=? AND l.实际归还时间 IS NULL";
    if (barcode) loans += " AND l.实体书ID=?";
    if (!q.prepare("SELECT (SELECT COUNT(*)" + holds + "),COUNT(*),"
                   "COUNT(CASE WHEN l.应还时间<? THEN 1 END)" + loans))
        return {std::nullopt, Error::DatabaseError, "准备统计柜台记录失败"};
    q.addBindValue(bookId);
    q.addBindValue(now);
    q.addBindValue(now);
    q.addBindValue(bookId);
    if (barcode) q.addBindValue(*barcode);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "统计柜台记录失败"};
    desk.checkoutCount = q.value(0).toULongLong();
    desk.checkinCount = q.value(1).toULongLong();
    desk.overdueCount = q.value(2).toULongLong();
    q.finish();

    QString sql = "SELECT u.读者ID,u.姓名,u.学号或工号,";
    bool checkout = tab == DeskTab::Checkout;
    if (checkout) {
        desk.total = desk.checkoutCount;
        sql += "r.预约ID,r.名额分配时间,r.取书截止时间" + holds + " ORDER BY r.取书截止时间,r.预约ID";
    } else {
        desk.total = tab == DeskTab::Checkin ? desk.checkinCount : desk.overdueCount;
        sql += "l.借阅ID,l.借出时间,l.应还时间,l.实体书ID,(l.应还时间<?)" + loans;
        if (tab == DeskTab::Overdue) sql += " AND l.应还时间<?";
        sql += " ORDER BY l.应还时间,l.借阅ID";
    }
    if (!q.prepare(sql + " LIMIT ? OFFSET ?"))
        return {std::nullopt, Error::DatabaseError, "准备柜台分页失败"};
    if (!checkout) q.addBindValue(now);
    q.addBindValue(bookId);
    if (checkout) q.addBindValue(now);
    if (!checkout && barcode) q.addBindValue(*barcode);
    if (tab == DeskTab::Overdue) q.addBindValue(now);
    q.addBindValue(pageSize);
    q.addBindValue(qint64(page - 1) * pageSize);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询柜台分页失败"};
    while (q.next()) {
        DeskRow row;
        row.readerId = q.value(0).toUInt();
        row.readerName = q.value(1).toString();
        row.accountNo = q.value(2).toString();
        if (checkout) {
            row.reservationId = q.value(3).toUInt();
            row.allocatedAt = databaseTime(q.value(4));
            row.expiresAt = databaseTime(q.value(5));
        } else {
            row.loanId = q.value(3).toUInt();
            row.borrowedAt = databaseTime(q.value(4));
            row.dueAt = databaseTime(q.value(5));
            row.barcode = q.value(6).toString();
            row.overdue = q.value(7).toBool();
        }
        desk.items.append(row);
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取柜台记录失败"};
    q.finish();
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交柜台名额刷新失败"};
    rollback.dismiss();
    return {desk, Error::None, {}};
}
}
