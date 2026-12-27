#include "library.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QScopeGuard>

namespace library {
Result<QList<LoanInfo>> LibraryService::getMyLoans(LoanScope scope)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    LoanFilter filter;
    filter.scope = scope;
    return readLoans(filter, current->id);
}

Result<Page<ActivityRow>> LibraryService::getMyActivity(ActivityTab tab, int page, int pageSize)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    if (page < 1 || pageSize < 1)
        return {std::nullopt, Error::InvalidInput, "页码和每页条数必须为正数"};
    QString filter;
    switch (tab) {
    case ActivityTab::All: break;
    case ActivityTab::Pending: filter = " WHERE state_name='待取书'"; break;
    case ActivityTab::OnLoan: filter = " WHERE state_name='在借'"; break;
    case ActivityTab::Overdue: filter = " WHERE state_name='逾期'"; break;
    case ActivityTab::Returned: filter = " WHERE state_name='已还'"; break;
    default: return {std::nullopt, Error::InvalidInput, "借阅标签无效"};
    }
    // 一次查询同时取总数和分页，翻到空页时仍保留真实总数。
    QString sql =
        "WITH activity AS ("
        "SELECT 0 AS kind,r.预约ID AS rid,r.书目ID AS bid,'待取书' AS state_name,"
        "NULL AS barcode,r.名额分配时间 AS started,r.取书截止时间 AS deadline,NULL AS finished,"
        "r.名额分配时间 AS event_time,0 AS renewals FROM 预约信息表 r "
        "WHERE r.读者ID=? AND r.预约状态='待取书' AND r.取书截止时间>CURRENT_TIMESTAMP "
        "UNION ALL "
        "SELECT 1,l.借阅ID,c.书目ID,CASE WHEN l.实际归还时间 IS NOT NULL THEN '已还' "
        "WHEN CURRENT_TIMESTAMP>l.应还时间 THEN '逾期' ELSE '在借' END,"
        "l.实体书ID,l.借出时间,l.应还时间,l.实际归还时间,COALESCE(l.实际归还时间,l.借出时间),l.续借次数 "
        "FROM 借阅信息表 l JOIN 实体书表 c ON c.唯一条形码=l.实体书ID WHERE l.读者ID=?),"
        "filtered AS (SELECT * FROM activity" + filter + "),"
        "paged AS (SELECT * FROM filtered ORDER BY event_time DESC,kind,rid DESC LIMIT ? OFFSET ?) "
        "SELECT totals.n,p.kind,p.rid,p.bid,b.书名,p.state_name,p.barcode,p.started,p.deadline,p.finished,p.renewals "
        "FROM (SELECT COUNT(*) AS n FROM filtered) totals LEFT JOIN paged p ON 1=1 "
        "LEFT JOIN 图书信息表 b ON b.书目ID=p.bid ORDER BY p.event_time DESC,p.kind,p.rid DESC";
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare(sql))
        return {std::nullopt, Error::DatabaseError, "准备查询借阅列表失败"};
    q.addBindValue(current->id);
    q.addBindValue(current->id);
    q.addBindValue(pageSize);
    q.addBindValue(qint64(page - 1) * pageSize);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询借阅列表失败"};
    Page<ActivityRow> result;
    result.page = page;
    result.pageSize = pageSize;
    while (q.next()) {
        result.total = q.value(0).toULongLong();
        if (q.isNull(1)) continue;
        ActivityRow row{};
        row.recordId = q.value(2).toUInt();
        row.bookId = q.value(3).toUInt();
        row.title = q.value(4).toString();
        row.status = q.value(5).toString();
        if (q.value(1).toInt() == 0) {
            row.recordKind = RecordKind::Reservation;
            row.allocatedAt = databaseTime(q.value(7));
            row.expiresAt = databaseTime(q.value(8));
        } else {
            row.recordKind = RecordKind::Loan;
            row.barcode = q.value(6).toString();
            row.borrowedAt = databaseTime(q.value(7));
            row.dueAt = databaseTime(q.value(8));
            row.returnedAt = databaseTime(q.value(9));
            row.renewalCount = q.value(10).toInt();
        }
        result.items.append(row);
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取借阅列表失败"};
    return {result, Error::None, {}};
}

Result<LoanSummary> LibraryService::getMyLoanSummary()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    // 两张表分开统计，避免多条预约和多笔借阅组合后重复计数。
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare(
        "SELECT r.读者类型,COUNT(l.借阅ID),COUNT(CASE WHEN CURRENT_TIMESTAMP>l.应还时间 THEN 1 END),"
        "(SELECT COUNT(*) FROM 预约信息表 WHERE 读者ID=? AND 预约状态='待取书' AND 取书截止时间>CURRENT_TIMESTAMP) "
        "FROM 读者信息表 r LEFT JOIN 借阅信息表 l ON l.读者ID=r.读者ID AND l.实际归还时间 IS NULL "
        "WHERE r.读者ID=? GROUP BY r.读者类型"))
        return {std::nullopt, Error::DatabaseError, "准备查询借阅摘要失败"};
    q.addBindValue(current->id);
    q.addBindValue(current->id);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "查询借阅摘要失败"};
    LoanSummary result;
    QString type = q.value(0).toString();
    if (type == "学生") result.borrowLimit = studentLimit;
    else if (type == "教职工") result.borrowLimit = staffLimit;
    else return {std::nullopt, Error::Forbidden, "未配置该读者类型的借阅规则"};
    result.borrowedCount = q.value(1).toULongLong();
    result.overdueCount = q.value(2).toULongLong();
    result.pendingPickupCount = q.value(3).toULongLong();
    return {result, Error::None, {}};
}

// 设置明确的目标状态。重复点击或重试同一个请求不会把已收藏的书反向取消。
Result<bool> LibraryService::setFavorite(Id bookId, bool favorite)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    if (!bookId) return {std::nullopt, Error::InvalidInput, "请选择图书"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "无法开始收藏操作"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    auto reader = requireActiveReader();
    if (!reader.data) return {std::nullopt, reader.code, reader.message};
    auto saved = isFavorite(bookId);
    if (!saved.data) return saved;
    if (*saved.data != favorite) {
        QSqlQuery q(db);
        if (!q.prepare(favorite ? "INSERT INTO 图书收藏表(读者ID,书目ID) VALUES(?,?)"
                                : "DELETE FROM 图书收藏表 WHERE 读者ID=? AND 书目ID=?"))
            return {std::nullopt, Error::DatabaseError, "准备修改收藏失败"};
        q.addBindValue(*reader.data);
        q.addBindValue(bookId);
        if (!q.exec()) return {std::nullopt, Error::DatabaseError, "修改收藏失败"};
    }
    if (!db.commit()) return {std::nullopt, Error::DatabaseError, "提交收藏失败"};
    rollback.dismiss();
    return {favorite, Error::None, {}};
}

// 区分“该书目不存在”和“本人未收藏”，不要求图书已有可借副本。
Result<bool> LibraryService::isFavorite(Id bookId)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    if (!bookId) return {std::nullopt, Error::InvalidInput, "请选择图书"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("SELECT EXISTS(SELECT 1 FROM 图书收藏表 f "
        "WHERE f.读者ID=? AND f.书目ID=b.书目ID) FROM 图书信息表 b WHERE b.书目ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备查询收藏状态失败"};
    q.addBindValue(current->id);
    q.addBindValue(bookId);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "查询收藏状态失败"};
    if (!q.isValid()) return {std::nullopt, Error::NotFound, "未找到该书目"};
    return {q.value(0).toBool(), Error::None, {}};
}

// 使用现有书目卡片，书名、封面与库存随馆藏更新。
Result<QList<BookCard>> LibraryService::getMyFavorites()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("SELECT b.*,f.收藏时间 AS saved_at FROM 图书收藏表 f JOIN 图书信息表 b ON b.书目ID=f.书目ID "
                                  "WHERE f.读者ID=? ORDER BY f.收藏时间 DESC,f.书目ID DESC"))
        return {std::nullopt, Error::DatabaseError, "准备查询我的收藏失败"};
    q.addBindValue(current->id);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "查询我的收藏失败"};
    QList<BookCard> books;
    while (q.next()) {
        auto book = readBookCard(q);
        book.favoritedAt = q.value("saved_at").toDateTime();
        books.append(book);
    }
    if (q.lastError().isValid()) return {std::nullopt, Error::DatabaseError, "读取我的收藏失败"};
    return {books, Error::None, {}};
}
}
