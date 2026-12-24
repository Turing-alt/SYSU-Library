#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 新书目由数据库生成 ID，四项库存使用建表时设定的默认值 0。
Result<BookDetail> LibraryService::addBook(const BookForm &form)
{
    return saveBook(form, std::nullopt);
}

// 修改指定书目的资料。书目 ID 用来定位记录，不参与修改。
Result<BookDetail> LibraryService::updateBook(Id bookId, const BookForm &form)
{
    return saveBook(form, bookId);
}

// 两个表单的字段相同，统一校验并绑定参数，避免漏存某一项。
Result<BookDetail> LibraryService::saveBook(const BookForm &form, std::optional<Id> bookId)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    if (bookId == 0 || form.title.trimmed().isEmpty() || form.author.trimmed().isEmpty())
        return {std::nullopt, Error::InvalidInput, "请核对书目编号、书名和作者"};
    const QString english = form.englishTitle.trimmed();
    if (english.toUcs4().size() > 200)
        return {std::nullopt, Error::InvalidInput, "英文书名最多 200 个字符"};
    if (form.publicationYear && (*form.publicationYear < 1 || *form.publicationYear > 9999))
        return {std::nullopt, Error::InvalidInput, "出版年份请填 1 至 9999 的整数或留空"};
    if (form.pageCount && *form.pageCount < 1)
        return {std::nullopt, Error::InvalidInput, "页数请填正整数或留空"};

    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "无法开始保存书目"};
    // 中途遇错返回时，自动撤销本次修改。提交成功后调用 dismiss()。
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery query(db);
    QString sql;
    if (bookId)
        sql = "UPDATE 图书信息表 SET 书名=?,作者=?,ISBN=?,出版社=?,分类=?,简介=?,封面路径=?,"
              "英文书名=?,出版年份=?,页数=? WHERE 书目ID=?";
    else
        sql = "INSERT INTO 图书信息表 (书名,作者,ISBN,出版社,分类,简介,封面路径,英文书名,出版年份,页数) "
              "VALUES (?,?,?,?,?,?,?,?,?,?)";
    if (!query.prepare(sql))
        return {std::nullopt, Error::DatabaseError, "准备书目保存失败"};
    query.addBindValue(form.title.trimmed());
    query.addBindValue(form.author.trimmed());
    query.addBindValue(form.isbn);
    query.addBindValue(form.publisher);
    query.addBindValue(form.category);
    query.addBindValue(form.synopsis);
    query.addBindValue(form.coverPath);
    query.addBindValue(english.isEmpty() ? QVariant() : QVariant(english));
    query.addBindValue(form.publicationYear ? QVariant(*form.publicationYear) : QVariant());
    query.addBindValue(form.pageCount ? QVariant(*form.pageCount) : QVariant());
    if (bookId)
        query.addBindValue(*bookId);
    if (!query.exec())
        return {std::nullopt, Error::DatabaseError, "保存书目失败，请核对字段长度"};

    if (!bookId)
        bookId = query.lastInsertId().toUInt();
    query.finish();
    // 再读一次拿到实际保存的资料。修改不存在的书目也会在这里返回 NotFound。
    auto detail = readBookDetail(*bookId);
    if (!detail.data)
        return detail;
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交书目失败"};
    rollback.dismiss();
    return detail;
}

// 登记一册实物：库存加一、分配册序、写入条码，三步一起提交。
Result<CopyInfo> LibraryService::registerCopy(Id bookId, const QString &barcode, const QString &location)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    QString code = barcode.trimmed();
    if (bookId == 0 || code.isEmpty() || code.size() > 50)
        return {std::nullopt, Error::InvalidInput, "请输入有效的书目编号和条码（最多50个字符）"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "无法开始登记实体书"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery query(db);

    // 先更新书目行。MySQL 会锁住它，另一位馆员登记同书目时须等本次提交后再取册序。
    if (!query.prepare("UPDATE 图书信息表 SET 未上架数 = 未上架数 + 1 WHERE 书目ID = ?"))
        return {std::nullopt, Error::DatabaseError, "准备库存更新失败"};
    query.addBindValue(bookId);
    if (!query.exec())
        return {std::nullopt, Error::DatabaseError, "更新库存失败"};
    if (query.numRowsAffected() == 0)
        return {std::nullopt, Error::NotFound, "未找到该书目"};

    if (!query.prepare("SELECT COALESCE(MAX(该书目第几本ID), 0) + 1 FROM 实体书表 WHERE 书目ID = ?"))
        return {std::nullopt, Error::DatabaseError, "准备册序查询失败"};
    query.addBindValue(bookId);
    if (!query.exec() || !query.next())
        return {std::nullopt, Error::DatabaseError, "读取册序失败"};
    const auto nextNo = query.value(0).toULongLong();
    query.finish();

    if (!query.prepare("INSERT INTO 实体书表 (书目ID,该书目第几本ID,唯一条形码,馆藏位置,状态) "
                       "VALUES (?,?,?,?,'待上架')"))
        return {std::nullopt, Error::DatabaseError, "准备实体书登记失败"};
    query.addBindValue(bookId);
    query.addBindValue(nextNo);
    query.addBindValue(code);
    query.addBindValue(location.trimmed());
    if (!query.exec()) {
        // 数据库的唯一约束负责拦截重复扫码，事务随即撤销刚才的库存加一。
        QString error = query.lastError().nativeErrorCode();
        if (error == "1062")
            return {std::nullopt, Error::InvalidInput, "条码已登记，请核对实物"};
        return {std::nullopt, Error::DatabaseError, "登记实体书失败"};
    }

    if (!query.prepare("SELECT b.书名, c.该状态时间 FROM 实体书表 c JOIN 图书信息表 b "
                       "ON b.书目ID=c.书目ID WHERE c.唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备登记回执失败"};
    query.addBindValue(code);
    if (!query.exec() || !query.next())
        return {std::nullopt, Error::DatabaseError, "读取登记回执失败"};
    CopyInfo copy;
    copy.bookId = bookId;
    copy.copyNo = Id(nextNo);
    copy.title = query.value("书名").toString();
    copy.barcode = code;
    copy.location = location.trimmed();
    copy.status = "待上架";
    copy.statusAt = databaseTime(query.value("该状态时间"));
    copy.pendingSource = "新登记";
    query.finish();
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交实体书登记失败"};
    rollback.dismiss();
    return {copy, Error::None, {}};
}

// 列出等待馆员上架的实体书。按书名或完整条码筛选，等待最久的排在前面。
Result<QList<CopyInfo>> LibraryService::listPendingShelving(const QString &keyword)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QSqlQuery query(db);
    // 一册书首次登记后没有归还记录，再次因归还进入待上架时，可以查到归还记录。
    if (!query.prepare("SELECT b.书名,c.*, EXISTS (SELECT 1 FROM 借阅信息表 l "
                       "WHERE l.实体书ID=c.唯一条形码 AND l.实际归还时间 IS NOT NULL) AS 已归还过 "
                       "FROM 实体书表 c JOIN 图书信息表 b ON b.书目ID=c.书目ID "
                       "WHERE c.状态='待上架' AND (INSTR(b.书名,?)>0 OR c.唯一条形码=?) "
                       "ORDER BY c.该状态时间,c.书目ID,c.该书目第几本ID"))
        return {std::nullopt, Error::DatabaseError, "准备待上架查询失败"};
    // INSTR 查找关键词出现的位置；空字符串匹配全部书名。
    const QString term = keyword.trimmed().isEmpty() ? QStringLiteral("") : keyword.trimmed();
    query.addBindValue(term);
    query.addBindValue(term);
    if (!query.exec())
        return {std::nullopt, Error::DatabaseError, "查询待上架清单失败"};
    QList<CopyInfo> copies;
    while (query.next()) {
        CopyInfo copy;
        copy.bookId = query.value("书目ID").toUInt();
        copy.title = query.value("书名").toString();
        copy.copyNo = query.value("该书目第几本ID").toUInt();
        copy.barcode = query.value("唯一条形码").toString();
        copy.location = query.value("馆藏位置").toString();
        copy.status = query.value("状态").toString();
        copy.statusAt = databaseTime(query.value("该状态时间"));
        copy.pendingSource = query.value("已归还过").toBool() ? "归还" : "新登记";
        copies.append(copy);
    }
    if (query.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取待上架清单失败"};
    return {copies, Error::None, {}};
}
}
