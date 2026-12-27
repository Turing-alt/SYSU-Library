#include "library.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 热门借阅：统计全馆最近 30 天的借出次数，暂时无可借册的书按半分排序。
Result<QList<BookCard>> LibraryService::getRecommendedBooks(int limit)
{
    if (limit < 1) {
        return {std::nullopt, Error::InvalidInput, "推荐数量必须大于零"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    // 时间以数据库为准。
    QString since = "DATE_SUB(CURRENT_TIMESTAMP, INTERVAL 30 DAY)";

    // 用条码把借阅记录对应到实体书，按书目 ID 统计借出次数。
    // LEFT JOIN 保留没有借阅记录的书，COALESCE 将这类书的次数记为 0。
    QString sql =
        "SELECT b.* FROM 图书信息表 b "
        "LEFT JOIN (SELECT c.书目ID, COUNT(*) AS 借出次数 "
        "FROM 借阅信息表 l JOIN 实体书表 c ON c.唯一条形码 = l.实体书ID "
        "WHERE l.借出时间 >= " + since + " AND l.借出时间 <= CURRENT_TIMESTAMP "
        "GROUP BY c.书目ID) r ON r.书目ID = b.书目ID "
        "ORDER BY COALESCE(r.借出次数, 0) * "
        "(CASE WHEN b.可借出数 > 0 THEN 1.0 ELSE 0.5 END) DESC, "
        "(b.可借出数 > 0) DESC, b.书目ID LIMIT ?";
    QSqlQuery query(db);
    if (!query.prepare(sql)) {
        return {std::nullopt, Error::DatabaseError, "准备首页推荐查询失败"};
    }
    query.addBindValue(limit);
    if (!query.exec()) {
        return {std::nullopt, Error::DatabaseError, "查询首页推荐失败"};
    }

    // 每读到一条书目，就转换为前端可直接使用的 BookCard。
    QList<BookCard> books;
    while (query.next()) {
        books.append(readBookCard(query));
    }
    if (query.lastError().isValid()) {
        return {std::nullopt, Error::DatabaseError, "读取首页推荐结果失败"};
    }
    return {books, Error::None, QString()};
}

// 猜你喜欢：按本人借过的分类，推荐同分类中尚未借过的书。
Result<QList<BookCard>> LibraryService::getPersonalizedBooks(int limit)
{
    if (limit < 1) {
        return {std::nullopt, Error::InvalidInput, "推荐数量必须大于零"};
    }
    if (!current || current->role != Role::Reader) {
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    // history 保存本人每次正式借出的书目和分类，包括已经归还的记录。
    // interest 把相同分类放在一起计数，例如借过 3 次文学类书，文学类就是 3 分。
    QSqlQuery query(db);
    if (!query.prepare(
            "WITH history AS (SELECT b.书目ID, b.分类 FROM 借阅信息表 l "
            "JOIN 实体书表 c ON c.唯一条形码 = l.实体书ID "
            "JOIN 图书信息表 b ON b.书目ID = c.书目ID "
            "WHERE l.读者ID = ? AND l.借出时间 <= CURRENT_TIMESTAMP), "
            "interest AS (SELECT 分类, COUNT(*) AS 次数 FROM history "
            "WHERE TRIM(分类) <> '' GROUP BY 分类) "
            "SELECT b.* FROM 图书信息表 b JOIN interest i ON i.分类 = b.分类 "
            "WHERE NOT EXISTS (SELECT 1 FROM history h WHERE h.书目ID = b.书目ID) "
            "ORDER BY i.次数 * (CASE WHEN b.可借出数 > 0 THEN 1.0 ELSE 0.5 END) DESC, "
            "(b.可借出数 > 0) DESC, b.书目ID LIMIT ?")) {
        return {std::nullopt, Error::DatabaseError, "准备个人推荐查询失败"};
    }
    query.addBindValue(current->id);
    query.addBindValue(limit);
    if (!query.exec()) {
        return {std::nullopt, Error::DatabaseError, "查询个人推荐失败"};
    }

    QList<BookCard> books;
    while (query.next()) {
        books.append(readBookCard(query));
    }
    if (query.lastError().isValid()) {
        return {std::nullopt, Error::DatabaseError, "读取个人推荐失败"};
    }
    // 新读者或已看完匹配书目的读者，显示全馆热门作为备用列表。
    if (books.isEmpty()) {
        return getRecommendedBooks(limit);
    }
    return {books, Error::None, QString()};
}

// 按当前书目的分类查找其他书，最多返回 limit 本。
Result<QList<BookCard>> LibraryService::getRelatedBooks(Id bookId, int limit)
{
    if (bookId == 0 || limit < 1) {
        return {std::nullopt, Error::InvalidInput, "请核对书目编号和推荐数量"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    // 同一张书目表用 base 表示当前书，用 b 表示同分类的其他书。
    // LEFT JOIN 会保留当前书。因此书目不存在时查不到行，有书但无相关推荐时 b 的字段为空。
    QSqlQuery query(db);
    if (!query.prepare(
            "SELECT b.* FROM 图书信息表 base LEFT JOIN 图书信息表 b "
            "ON b.分类 = base.分类 AND TRIM(base.分类) <> '' AND b.书目ID <> base.书目ID "
            "WHERE base.书目ID = ? ORDER BY b.书目ID LIMIT ?")) {
        return {std::nullopt, Error::DatabaseError, "准备相关推荐查询失败"};
    }
    query.addBindValue(bookId);
    query.addBindValue(limit);
    if (!query.exec()) {
        return {std::nullopt, Error::DatabaseError, "查询相关推荐失败"};
    }
    if (!query.next()) {
        if (query.lastError().isValid()) {
            return {std::nullopt, Error::DatabaseError, "读取相关推荐结果失败"};
        }
        return {std::nullopt, Error::NotFound, "未找到该书目"};
    }

    QList<BookCard> books;
    if (query.value("书目ID").isNull()) {
        return {books, Error::None, QString()};
    }

    // 第一行已经用 next() 读到，do...while 从这行开始加入推荐列表。
    do {
        books.append(readBookCard(query));
    } while (query.next());
    if (query.lastError().isValid()) {
        return {std::nullopt, Error::DatabaseError, "读取相关推荐结果失败"};
    }
    return {books, Error::None, QString()};
}
}
