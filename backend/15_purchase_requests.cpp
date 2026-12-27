#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
Result<RequestInfo> LibraryService::submitPurchaseRequest(const RequestForm &form)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    RequestInfo item;
    item.title = form.title.trimmed();
    item.author = form.author.trimmed();
    item.isbn = form.isbn.trimmed();
    item.reason = form.reason.trimmed();
    item.readerId = current->id;
    item.readerName = current->name;
    if (item.title.isEmpty() || item.title.toUcs4().size() > 200 || item.author.toUcs4().size() > 150
        || item.isbn.toUcs4().size() > 20 || item.reason.toUtf8().size() > 65535)
        return {std::nullopt, Error::InvalidInput, "请填写书名并核对荐购字段长度"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};

    // 有 ISBN 时区分版本。无 ISBN 时按书名和填写的作者匹配。只有登记了实体册才拦截。
    QString isbn = item.isbn;
    isbn.remove('-').remove(' ');
    QString sql = "SELECT 1 FROM 图书信息表 b JOIN 实体书表 c ON c.书目ID=b.书目ID WHERE ";
    if (!isbn.isEmpty())
        sql += "UPPER(REPLACE(REPLACE(b.ISBN,'-',''),' ',''))=?";
    else
        sql += item.author.isEmpty() ? "b.书名=?" : "b.书名=? AND b.作者=?";
    QSqlQuery q(db);
    if (!q.prepare(sql + " LIMIT 1"))
        return {std::nullopt, Error::DatabaseError, "准备核对馆藏失败"};
    q.addBindValue(isbn.isEmpty() ? item.title : isbn.toUpper());
    if (isbn.isEmpty() && !item.author.isEmpty()) q.addBindValue(item.author);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "核对馆藏失败"};
    if (q.next())
        return {std::nullopt, Error::AlreadyCatalogued, "馆内已有实体书，请到图书详情查看预约或排队入口"};
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取馆藏失败"};
    q.finish();
    if (!db.transaction())
        return {std::nullopt, Error::DatabaseError, "无法开始提交荐购"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    auto active = requireActiveReader();
    if (!active.data) return {std::nullopt, active.code, active.message};
    if (!q.prepare("INSERT INTO 荐购信息表(读者ID,荐购书名,作者,ISBN,理由) VALUES(?,?,?,?,?)"))
        return {std::nullopt, Error::DatabaseError, "准备提交荐购失败"};
    q.addBindValue(item.readerId);
    q.addBindValue(item.title);
    q.addBindValue(item.author);
    q.addBindValue(item.isbn);
    q.addBindValue(item.reason);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "提交荐购失败"};
    item.requestId = q.lastInsertId().toUInt();
    q.finish();
    auto saved = readPurchaseRequests(current->id, {}, ReplyFilter::All, item.requestId);
    if (!saved.data || saved.data->isEmpty() || !db.commit())
        return {std::nullopt, Error::DatabaseError, "读取或提交荐购失败"};
    rollback.dismiss();
    return {saved.data->first(), Error::None, {}};
}

Result<QList<RequestInfo>> LibraryService::getMyPurchaseRequests()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    return readPurchaseRequests(current->id, {}, ReplyFilter::All);
}

Result<QList<RequestInfo>> LibraryService::listPurchaseRequests(const QString &keyword, ReplyFilter filter)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    return readPurchaseRequests({}, keyword.trimmed(), filter);
}

Result<QList<RequestInfo>> LibraryService::readPurchaseRequests(std::optional<Id> readerId, const QString &keyword,
                                                               ReplyFilter filter, std::optional<Id> requestId)
{
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    QString sql = "SELECT p.荐购ID,p.读者ID,r.姓名,p.荐购书名,p.作者,p.ISBN,p.理由,p.是否回复,p.回复,"
                  "p.处理状态,p.提交时间,p.关联书目ID,p.已发送到书通知 "
                  "FROM 荐购信息表 p JOIN 读者信息表 r ON p.读者ID=r.读者ID WHERE 1=1";
    if (readerId) sql += " AND p.读者ID=?";
    if (requestId) sql += " AND p.荐购ID=?";
    if (!keyword.isEmpty()) sql += " AND INSTR(p.荐购书名,?)>0";
    switch (filter) {
    case ReplyFilter::All: break;
    case ReplyFilter::Unreplied: sql += " AND p.是否回复=0"; break;
    case ReplyFilter::Replied: sql += " AND p.是否回复=1"; break;
    default: return {std::nullopt, Error::InvalidInput, "回复筛选条件无效"};
    }
    QSqlQuery q(db);
    if (!q.prepare(sql + " ORDER BY p.荐购ID DESC"))
        return {std::nullopt, Error::DatabaseError, "准备查询荐购失败"};
    if (readerId) q.addBindValue(*readerId);
    if (requestId) q.addBindValue(*requestId);
    if (!keyword.isEmpty()) q.addBindValue(keyword);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询荐购失败"};
    QList<RequestInfo> items;
    while (q.next()) {
        RequestInfo item;
        item.requestId = q.value(0).toUInt();
        item.readerId = q.value(1).toUInt();
        item.readerName = q.value(2).toString();
        item.title = q.value(3).toString();
        item.author = q.value(4).toString();
        item.isbn = q.value(5).toString();
        item.reason = q.value(6).toString();
        item.replied = q.value(7).toBool();
        item.reply = q.value(8).toString();
        item.decision = q.value(9).toString();
        item.submittedAt = databaseTime(q.value(10));
        if (!q.isNull(11)) item.bookId = q.value(11).toUInt();
        item.notified = q.value(12).toBool();
        items.append(item);
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取荐购失败"};
    return {items, Error::None, {}};
}

Result<RequestInfo> LibraryService::replyToPurchaseRequest(Id requestId, const QString &reply)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    QString body = reply.trimmed();
    if (!requestId || body.isEmpty() || body.toUtf8().size() > 65535)
        return {std::nullopt, Error::InvalidInput, "请核对荐购编号和回复内容"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "无法开始回复荐购"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    // 条件更新，避免两个馆员同时处理时覆盖先提交的回复。
    QSqlQuery q(db);
    if (!q.prepare("UPDATE 荐购信息表 SET 是否回复=1,回复=? WHERE 荐购ID=? AND 是否回复=0"))
        return {std::nullopt, Error::DatabaseError, "准备回复荐购失败"};
    q.addBindValue(body);
    q.addBindValue(requestId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "保存回复失败"};
    bool changed = q.numRowsAffected() == 1;
    q.finish();
    auto rows = readPurchaseRequests({}, {}, ReplyFilter::All, requestId);
    if (!rows.data)
        return {std::nullopt, rows.code, rows.message};
    if (rows.data->isEmpty())
        return {std::nullopt, Error::NotFound, "未找到该荐购"};
    if (!changed)
        return {std::nullopt, Error::AlreadyProcessed, "该荐购已回复，请刷新列表"};
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交回复失败"};
    rollback.dismiss();
    return {rows.data->first(), Error::None, {}};
}
}
