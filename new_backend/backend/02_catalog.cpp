#include "library.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>

namespace library {
// 把查询结果中的一行书目信息放进 BookCard，供列表、详情和推荐共用。
BookCard LibraryService::readBookCard(const QSqlQuery &query)
{
    BookCard book;
    book.bookId = query.value("书目ID").toUInt();
    book.title = query.value("书名").toString();
    book.englishTitle = query.value("英文书名").toString();
    const auto year = query.value("出版年份");
    const auto pages = query.value("页数");
    if (!year.isNull()) book.publicationYear = year.toInt();
    if (!pages.isNull()) book.pageCount = pages.toInt();
    book.author = query.value("作者").toString();
    book.publisher = query.value("出版社").toString();
    book.category = query.value("分类").toString();
    book.coverPath = query.value("封面路径").toString();
    book.inventory.available = query.value("可借出数").toUInt();
    book.inventory.reserved = query.value("被预订数").toUInt();
    book.inventory.unshelved = query.value("未上架数").toUInt();
    book.inventory.borrowed = query.value("已借出数").toUInt();
    book.inventory.total = quint64(book.inventory.available) + book.inventory.reserved
                           + book.inventory.unshelved + book.inventory.borrowed;
    return book;
}

// 按关键词搜索馆藏。先数出匹配的书目，再取出当前页。
Result<Page<BookCard>> LibraryService::searchBooks(const QString &keyword, int page, int pageSize)
{
    if (page < 1 || pageSize < 1) {
        return {std::nullopt, Error::InvalidInput, "页码和每页条数必须大于零"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    QString term = keyword.trimmed();
    QString pattern = term;
    // LIKE 中的 % 和 _ 有特殊含义。给用户输入的这些字符加 !，就能按原字符搜索。
    pattern.replace("!", "!!");
    pattern.replace("%", "!%");
    pattern.replace("_", "!_");
    pattern = "%" + pattern + "%";

    // EXISTS 只判断该书目是否有匹配的实体书，多册对应同一个书目时仍只返回一行。
    const QString filter =
        " FROM 图书信息表 AS b WHERE b.书名 LIKE ? ESCAPE '!' OR b.作者 LIKE ? ESCAPE '!' "
        "OR b.英文书名 LIKE ? ESCAPE '!' "
        "OR b.书目ID = ? OR EXISTS (SELECT 1 FROM 实体书表 AS c "
        "WHERE c.书目ID = b.书目ID AND c.唯一条形码 = ?)";
    QSqlQuery countQuery(db);
    if (!countQuery.prepare("SELECT COUNT(*)" + filter)) {
        return {std::nullopt, Error::DatabaseError, "准备馆藏统计查询失败"};
    }
    countQuery.addBindValue(pattern);
    countQuery.addBindValue(pattern);
    countQuery.addBindValue(pattern);
    countQuery.addBindValue(term.toUInt());
    countQuery.addBindValue(term);
    if (!countQuery.exec() || !countQuery.next()) {
        return {std::nullopt, Error::DatabaseError, "统计馆藏搜索结果失败"};
    }

    Page<BookCard> result;
    result.total = countQuery.value(0).toULongLong();
    result.page = page;
    result.pageSize = pageSize;
    countQuery.finish();

    // 例如第 2 页每页 10 条，就跳过前 10 条。按书目 ID 排序让每页顺序固定。
    qint64 offset = qint64(page - 1) * pageSize;
    QSqlQuery query(db);
    if (!query.prepare("SELECT b.*" + filter + " ORDER BY b.书目ID LIMIT ? OFFSET ?")) {
        return {std::nullopt, Error::DatabaseError, "准备馆藏查询失败"};
    }
    query.addBindValue(pattern);
    query.addBindValue(pattern);
    query.addBindValue(pattern);
    query.addBindValue(term.toUInt());
    query.addBindValue(term);
    query.addBindValue(pageSize);
    query.addBindValue(offset);
    if (!query.exec()) {
        return {std::nullopt, Error::DatabaseError, "搜索馆藏失败"};
    }
    while (query.next()) {
        result.items.append(readBookCard(query));
    }
    if (query.lastError().isValid()) {
        return {std::nullopt, Error::DatabaseError, "读取馆藏搜索结果失败"};
    }
    return {result, Error::None, QString()};
}

// 查询一本书的详情，并根据库存和当前读者的预约给出页面操作。
Result<BookDetail> LibraryService::getBookDetail(Id bookId)
{
    if (bookId == 0) {
        return {std::nullopt, Error::InvalidInput, "请输入有效的书目编号"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    auto result = refreshBookReservations(bookId);
    if (!result.data) return {std::nullopt, result.code, result.message};
    return readBookDetail(bookId);
}

// 保存书目事务内也会读取详情，避免嵌套事务。
Result<BookDetail> LibraryService::readBookDetail(Id bookId)
{
    // 读者 ID 从登录会话取得。馆员和未登录用户使用 0，因此查不到个人预约。
    Id readerId = 0;
    if (current && current->role == Role::Reader) {
        readerId = current->id;
    }
    QSqlQuery query(db);
    if (!query.prepare(
            "SELECT b.*, "
            "EXISTS(SELECT 1 FROM 实体书表 c WHERE c.书目ID=b.书目ID) AS 有实体书, "
            "(SELECT COUNT(*) FROM 实体书表 c WHERE c.书目ID = b.书目ID AND c.状态 = '待上架') AS 待上架册数, "
            "(SELECT COUNT(*) FROM 实体书表 c WHERE c.书目ID = b.书目ID AND c.状态 = '已下架') AS 已下架册数, "
            "(SELECT r.预约ID FROM 预约信息表 r WHERE r.书目ID = b.书目ID AND r.读者ID = ? "
            "AND r.预约状态 = '待取书' AND r.取书截止时间 > CURRENT_TIMESTAMP) AS 有效预约ID "
            "FROM 图书信息表 b WHERE b.书目ID = ?")) {
        return {std::nullopt, Error::DatabaseError, "准备图书详情查询失败"};
    }
    query.addBindValue(readerId);
    query.addBindValue(bookId);
    if (!query.exec()) {
        return {std::nullopt, Error::DatabaseError, "查询图书详情失败"};
    }
    if (!query.next()) {
        if (query.lastError().isValid()) {
            return {std::nullopt, Error::DatabaseError, "读取图书详情失败"};
        }
        return {std::nullopt, Error::NotFound, "未找到该书目"};
    }

    // 先填写列表和详情共有的字段，再填 ISBN、简介等详情字段。
    BookDetail detail;
    BookCard &card = detail;
    card = readBookCard(query);
    detail.isbn = query.value("ISBN").toString();
    detail.synopsis = query.value("简介").toString();
    detail.pendingShelving = query.value("待上架册数").toUInt();
    detail.removedFromShelf = query.value("已下架册数").toUInt();

    // 已有预约优先显示回执。只要登记过实体书，全部下架时也可排队。
    if (readerId == 0) {
        if (!current) {
            detail.unavailableReason = "请先登录读者账号";
        }
    } else if (!query.value("有效预约ID").isNull()) {
        detail.reservationId = query.value("有效预约ID").toUInt();
        detail.action = BookAction::ViewReceipt;
    } else if (!query.value("有实体书").toBool()) {
        detail.action = BookAction::PurchaseRequest;
    } else if (detail.inventory.available > 0) {
        detail.action = BookAction::Reserve;
    } else {
        detail.action = BookAction::JoinWaitlist;
    }
    return {detail, Error::None, QString()};
}

// 馆员按书目查看每本实体书的条码、位置和状态。
Result<QList<CopyInfo>> LibraryService::listCopies(Id bookId)
{
    if (!current || current->role != Role::Admin) {
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    }
    if (bookId == 0) {
        return {std::nullopt, Error::InvalidInput, "请输入有效的书目编号"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    // LEFT JOIN 保留没有实体书的书目。这时能查到书名，册序为空。
    QSqlQuery query(db);
    if (!query.prepare("SELECT b.书名, c.该书目第几本ID, c.唯一条形码, c.馆藏位置, c.状态, c.该状态时间 "
                       "FROM 图书信息表 b LEFT JOIN 实体书表 c ON c.书目ID = b.书目ID "
                       "WHERE b.书目ID = ? ORDER BY c.该书目第几本ID")) {
        return {std::nullopt, Error::DatabaseError, "准备实体书查询失败"};
    }
    query.addBindValue(bookId);
    if (!query.exec()) {
        return {std::nullopt, Error::DatabaseError, "查询实体书失败"};
    }
    if (!query.next()) {
        if (query.lastError().isValid()) {
            return {std::nullopt, Error::DatabaseError, "读取实体书失败"};
        }
        return {std::nullopt, Error::NotFound, "未找到该书目"};
    }

    QList<CopyInfo> copies;
    if (query.value("该书目第几本ID").isNull()) {
        return {copies, Error::None, QString()};
    }
    // 第一行已经读到，用 do...while 处理第一册及后续每一册。
    do {
        CopyInfo copy;
        copy.bookId = bookId;
        copy.title = query.value("书名").toString();
        copy.copyNo = query.value("该书目第几本ID").toUInt();
        copy.barcode = query.value("唯一条形码").toString();
        copy.location = query.value("馆藏位置").toString();
        copy.status = query.value("状态").toString();
        copy.statusAt = databaseTime(query.value("该状态时间"));
        copies.append(copy);
    } while (query.next());
    if (query.lastError().isValid()) {
        return {std::nullopt, Error::DatabaseError, "读取实体书失败"};
    }
    return {copies, Error::None, QString()};
}
}
