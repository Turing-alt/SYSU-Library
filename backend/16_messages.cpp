#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
// 调用方持有事务。发送失败时，预约或上架也必须一起回滚。
Result<Id> LibraryService::sendPersonalMessage(Id readerId, const PersonalMessage &m)
{
    QSqlQuery q(db);
    if (!q.prepare("INSERT INTO 个人消息表(读者ID,消息类型,消息标题,消息内容,关联书目ID,关联预约ID,关联荐购ID,关联借阅ID)"
                   " VALUES(?,?,?,?,?,?,?,?)"))
        return {std::nullopt, Error::DatabaseError, "准备个人消息失败"};
    q.addBindValue(readerId);
    q.addBindValue(m.type);
    q.addBindValue(m.title);
    q.addBindValue(m.body);
    q.addBindValue(m.bookId);
    q.addBindValue(m.reservationId ? QVariant(*m.reservationId) : QVariant());
    q.addBindValue(m.requestId ? QVariant(*m.requestId) : QVariant());
    q.addBindValue(m.loanId ? QVariant(*m.loanId) : QVariant());
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "写入个人消息失败"};
    return {q.lastInsertId().toUInt(), Error::None, {}};
}

// 同一本书的绑定和上架均先锁书目。每位读者只收到一次到书消息。
Result<qint64> LibraryService::notifyArrivals(Id bookId, const QString &title)
{
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 读者ID,荐购ID FROM 荐购信息表 WHERE 关联书目ID=? AND 处理状态='已采纳' "
                   "AND 已发送到书通知=0 ORDER BY 读者ID,荐购ID" + lock))
        return {std::nullopt, Error::DatabaseError, "准备查询到书通知失败"};
    q.addBindValue(bookId);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询到书通知失败"};
    QList<QPair<Id,Id>> recipients;
    while (q.next()) {
        Id reader = q.value(0).toUInt();
        if (recipients.isEmpty() || recipients.last().first != reader)
            recipients.append({reader,q.value(1).toUInt()});
    }
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取到书通知失败"};
    q.finish();
    qint64 count = 0;
    for (auto [reader, request] : recipients) {
        if (!q.prepare("SELECT 消息ID FROM 个人消息表 WHERE 读者ID=? AND 关联书目ID=? AND 消息类型='荐购到书' LIMIT 1" + lock))
            return {std::nullopt, Error::DatabaseError, "准备核对到书消息失败"};
        q.addBindValue(reader);
        q.addBindValue(bookId);
        if (!q.exec())
            return {std::nullopt, Error::DatabaseError, "核对到书消息失败"};
        bool exists = q.next();
        if (q.lastError().isValid())
            return {std::nullopt, Error::DatabaseError, "读取到书消息失败"};
        q.finish();
        if (!exists) {
            PersonalMessage m;
            m.type = "荐购到书";
            m.title = "你荐购的书已上架";
            m.body = QString("《%1》已上架，点击查看最新库存和预约方式。").arg(title);
            m.bookId = bookId;
            m.requestId = request;
            auto sent = sendPersonalMessage(reader,m);
            if (!sent.data) return {std::nullopt,sent.code,sent.message};
            ++count;
        }
        if (!q.prepare("UPDATE 荐购信息表 SET 已发送到书通知=1 WHERE 读者ID=? AND 关联书目ID=? "
                       "AND 处理状态='已采纳' AND 已发送到书通知=0"))
            return {std::nullopt, Error::DatabaseError, "准备更新到书标记失败"};
        q.addBindValue(reader);
        q.addBindValue(bookId);
        if (!q.exec() || q.numRowsAffected()<1)
            return {std::nullopt, Error::DatabaseError, "更新到书标记失败"};
    }
    return {count,Error::None,{}};
}

Result<RequestInfo> LibraryService::finishPurchaseChange(Id requestId)
{
    auto rows = readPurchaseRequests({}, {}, ReplyFilter::All, requestId);
    if (!rows.data) return {std::nullopt,rows.code,rows.message};
    if (rows.data->isEmpty()) return {std::nullopt,Error::NotFound,"未找到荐购"};
    if (!db.commit()) return {std::nullopt,Error::DatabaseError,"提交荐购处理失败"};
    return {rows.data->first(),Error::None,{}};
}

Result<RequestInfo> LibraryService::setPurchaseDecision(Id requestId, bool accepted)
{
    if (!current || current->role!=Role::Admin)
        return {std::nullopt,Error::Forbidden,"请先登录管理员账号"};
    if (!requestId) return {std::nullopt,Error::InvalidInput,"荐购编号无效"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt,Error::DatabaseError,"无法开始处理荐购"};
    auto rollback = qScopeGuard([&]{ db.rollback(); });
    QSqlQuery q(db);
    if (!q.prepare("UPDATE 荐购信息表 SET 处理状态=? WHERE 荐购ID=? AND 处理状态='待处理'"))
        return {std::nullopt,Error::DatabaseError,"准备保存处理结果失败"};
    q.addBindValue(accepted ? "已采纳" : "未采纳");
    q.addBindValue(requestId);
    if (!q.exec()) return {std::nullopt,Error::DatabaseError,"保存处理结果失败"};
    if (!q.numRowsAffected()) {
        auto rows = readPurchaseRequests({}, {}, ReplyFilter::All, requestId);
        if (!rows.data) return {std::nullopt,rows.code,rows.message};
        if (rows.data->isEmpty()) return {std::nullopt,Error::NotFound,"未找到荐购"};
        return {std::nullopt,Error::AlreadyProcessed,"该荐购已处理，请刷新"};
    }
    q.finish();
    auto result = finishPurchaseChange(requestId);
    if (result.data) rollback.dismiss();
    return result;
}

Result<RequestInfo> LibraryService::bindPurchaseRequestToBook(Id requestId, Id bookId)
{
    if (!current || current->role!=Role::Admin)
        return {std::nullopt,Error::Forbidden,"请先登录管理员账号"};
    if (!requestId || !bookId) return {std::nullopt,Error::InvalidInput,"请核对荐购和书目编号"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt,Error::DatabaseError,"无法开始绑定书目"};
    auto rollback = qScopeGuard([&]{ db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书名,作者,ISBN FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt,Error::DatabaseError,"准备核对书目失败"};
    q.addBindValue(bookId);
    if (!q.exec()) return {std::nullopt,Error::DatabaseError,"核对书目失败"};
    if (!q.next()) return {std::nullopt,Error::NotFound,"未找到书目"};
    QString title = q.value(0).toString();
    QString author = q.value(1).toString().simplified();
    auto normalized = [](QString isbn) { return isbn.remove('-').remove(' ').toUpper(); };
    QString isbn = normalized(q.value(2).toString());
    q.finish();
    if (!q.prepare("SELECT 荐购书名,作者,ISBN,处理状态,关联书目ID FROM 荐购信息表 WHERE 荐购ID=?" + lock))
        return {std::nullopt,Error::DatabaseError,"准备核对荐购失败"};
    q.addBindValue(requestId);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt,Error::DatabaseError,"核对荐购失败"};
    if (!q.isValid()) return {std::nullopt,Error::NotFound,"未找到荐购"};
    if (!q.isNull(4)) return {std::nullopt,Error::AlreadyProcessed,"荐购已绑定"};
    if (q.value(3).toString()!="已采纳")
        return {std::nullopt,Error::InvalidInput,"只能绑定已采纳的荐购"};
    QString wanted = normalized(q.value(2).toString());
    QString wantedAuthor = q.value(1).toString().simplified();
    if (!isbn.isEmpty() && !wanted.isEmpty()) {
        if (isbn != wanted)
            return {std::nullopt,Error::Mismatch,"ISBN 不一致，请核对版本后重新选择书目"};
    } else if (title.simplified().compare(q.value(0).toString().simplified(), Qt::CaseInsensitive)
               || (!wantedAuthor.isEmpty() && wantedAuthor.compare(author, Qt::CaseInsensitive))) {
        return {std::nullopt,Error::Mismatch,"缺少可比对的 ISBN，书名或作者不符，请核对书目"};
    }
    q.finish();
    if (!q.prepare("UPDATE 荐购信息表 SET 关联书目ID=? WHERE 荐购ID=? AND 处理状态='已采纳' AND 关联书目ID IS NULL"))
        return {std::nullopt,Error::DatabaseError,"准备绑定荐购失败"};
    q.addBindValue(bookId);
    q.addBindValue(requestId);
    if (!q.exec()) return {std::nullopt,Error::DatabaseError,"绑定荐购失败"};
    if (!q.numRowsAffected()) {
        auto rows = readPurchaseRequests({}, {}, ReplyFilter::All, requestId);
        if (!rows.data) return {std::nullopt,rows.code,rows.message};
        if (rows.data->isEmpty()) return {std::nullopt,Error::NotFound,"未找到荐购"};
        if (rows.data->first().bookId) return {std::nullopt,Error::AlreadyProcessed,"荐购已绑定"};
        return {std::nullopt,Error::InvalidInput,"只能绑定已采纳的荐购"};
    }
    q.finish();
    // 馆员晚于上架操作才绑定时，在架或已借出的书也能补发通知。
    if (!q.prepare("SELECT 1 FROM 实体书表 WHERE 书目ID=? AND 状态 IN ('在架','已借出') LIMIT 1"))
        return {std::nullopt,Error::DatabaseError,"准备查询上架情况失败"};
    q.addBindValue(bookId);
    if (!q.exec()) return {std::nullopt,Error::DatabaseError,"查询上架情况失败"};
    bool arrived = q.next();
    if (q.lastError().isValid()) return {std::nullopt,Error::DatabaseError,"读取上架情况失败"};
    q.finish();
    if (arrived) {
        auto sent = notifyArrivals(bookId,title);
        if (!sent.data) return {std::nullopt,sent.code,sent.message};
    }
    auto result = finishPurchaseChange(requestId);
    if (result.data) rollback.dismiss();
    return result;
}

Result<QList<PersonalMessage>> LibraryService::getMyMessages()
{
    if (!current || current->role!=Role::Reader)
        return {std::nullopt,Error::Forbidden,"请先登录读者账号"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("SELECT 消息ID,消息类型,消息标题,消息内容,关联书目ID,关联预约ID,关联荐购ID,"
                                   "关联借阅ID,发送时间,是否已读 FROM 个人消息表 WHERE 读者ID=? ORDER BY 发送时间 DESC,消息ID DESC"))
        return {std::nullopt,Error::DatabaseError,"准备读取消息失败"};
    q.addBindValue(current->id);
    if (!q.exec()) return {std::nullopt,Error::DatabaseError,"查询消息失败"};
    QList<PersonalMessage> items;
    while (q.next()) {
        PersonalMessage m;
        m.messageId=q.value(0).toUInt();
        m.type=q.value(1).toString();
        m.title=q.value(2).toString();
        m.body=q.value(3).toString();
        m.bookId=q.value(4).toUInt();
        if (!q.isNull(5)) m.reservationId=q.value(5).toUInt();
        if (!q.isNull(6)) m.requestId=q.value(6).toUInt();
        if (!q.isNull(7)) m.loanId=q.value(7).toUInt();
        m.sentAt=databaseTime(q.value(8));
        m.isRead=q.value(9).toBool();
        items.append(m);
    }
    if (q.lastError().isValid()) return {std::nullopt,Error::DatabaseError,"读取消息失败"};
    return {items,Error::None,{}};
}

Result<quint64> LibraryService::getUnreadMessageCount()
{
    if (!current || current->role!=Role::Reader)
        return {std::nullopt,Error::Forbidden,"请先登录读者账号"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("SELECT COUNT(*) FROM 个人消息表 WHERE 读者ID=? AND 是否已读=0"))
        return {std::nullopt,Error::DatabaseError,"准备查询未读数失败"};
    q.addBindValue(current->id);
    if (!q.exec() || !q.next()) return {std::nullopt,Error::DatabaseError,"查询未读数失败"};
    return {q.value(0).toULongLong(),Error::None,{}};
}

Result<qint64> LibraryService::markMessageAsRead(Id messageId)
{
    if (!messageId) return {std::nullopt,Error::InvalidInput,"消息编号无效"};
    return markRead(messageId);
}

Result<qint64> LibraryService::markAllMessagesAsRead()
{
    return markRead({});
}

Result<qint64> LibraryService::markRead(std::optional<Id> messageId)
{
    if (!current || current->role!=Role::Reader)
        return {std::nullopt,Error::Forbidden,"请先登录读者账号"};
    QSqlQuery q(db);
    QString sql = "UPDATE 个人消息表 SET 是否已读=1 WHERE 读者ID=? AND 是否已读=0";
    if (messageId) sql += " AND 消息ID=?";
    if (!db.isOpen() || !q.prepare(sql))
        return {std::nullopt,Error::DatabaseError,"准备标记已读失败"};
    q.addBindValue(current->id);
    if (messageId) q.addBindValue(*messageId);
    if (!q.exec()) return {std::nullopt,Error::DatabaseError,"标记已读失败"};
    return {q.numRowsAffected(),Error::None,{}};
}
}
