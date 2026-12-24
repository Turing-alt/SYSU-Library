#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QUrl>
#include <QMap>

namespace library {
Result<NoticeInfo> LibraryService::publishAnnouncement(const QString &title, const QString &body)
{
    return saveAnnouncement({}, title, body);
}

Result<NoticeInfo> LibraryService::updateAnnouncement(Id noticeId, const QString &title, const QString &body)
{
    return saveAnnouncement(noticeId, title, body);
}

Result<NoticeInfo> LibraryService::saveAnnouncement(std::optional<Id> noticeId, const QString &title, const QString &body)
{
    return saveAnnouncement(noticeId,title,body,std::nullopt);
}

static bool upgraded(QSqlDatabase db)
{
    QSqlQuery q(db);
    return q.exec("SELECT 公告版本 FROM 公告信息表 LIMIT 0");
}

Result<NoticeInfo> LibraryService::saveAnnouncement(std::optional<Id> noticeId,const QString &title,
                                                    const QString &body,std::optional<NoticeOptions> options)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    QString heading = title.trimmed(), content = body.trimmed();
    if (noticeId == 0 || heading.isEmpty() || content.isEmpty()
        || heading.toUcs4().size() > 200 || content.toUtf8().size() > 65535)
        return {std::nullopt, Error::InvalidInput, "请核对公告编号、标题和正文长度"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "无法开始保存公告"};
    auto rollback = qScopeGuard([&]{ db.rollback(); });
    QSqlQuery q(db);
    const bool extended=upgraded(db);
    const auto fields=options.value_or(NoticeOptions{});
    if (!extended && (!fields.start.isEmpty() || !fields.end.isEmpty() || !fields.department.isEmpty() || !fields.links.isEmpty()))
        return {std::nullopt,Error::DatabaseError,"请先由管理员执行 notice_upgrade.sql 升级公告表。"};
    if (fields.department.size()>120 || fields.links.toUtf8().size()>65535)
        return {std::nullopt,Error::InvalidInput,"发布部门或附件链接过长。"};
    for (const auto &line:fields.links.split('\n',Qt::SkipEmptyParts)) {
        QUrl url(line.trimmed(),QUrl::StrictMode);
        if (!url.isValid() || url.scheme()!="https" || url.host().isEmpty() || !url.userInfo().isEmpty())
            return {std::nullopt,Error::InvalidInput,"请每行填写一个有效的 HTTPS 附件链接。"};
    }
    const QString fmt="yyyy-MM-dd HH:mm";
    const bool pin=!fields.start.isEmpty() || !fields.end.isEmpty();
    if (pin) {
        if (!QDateTime::fromString(fields.start,fmt).isValid() || !QDateTime::fromString(fields.end,fmt).isValid()
            || fields.start>=fields.end)
            return {std::nullopt,Error::InvalidInput,"请按 yyyy-MM-dd HH:mm 输入起止时间，结束时间须晚于开始时间。"};
        // Serialize competing schedules, including the first pin on an empty board.
        if (!q.exec("SELECT 编号 FROM 公告置顶锁 WHERE 编号=1 FOR UPDATE") || !q.next())
            return {std::nullopt,Error::DatabaseError,"无法锁定置顶计划。"};
        q.finish();
        if (!q.exec("SELECT 公告ID,DATE_FORMAT(置顶开始时间,'%Y-%m-%d %H:%i'),"
                    "DATE_FORMAT(置顶结束时间,'%Y-%m-%d %H:%i') "
                    "FROM 公告信息表 WHERE 置顶开始时间 IS NOT NULL FOR UPDATE"))
            return {std::nullopt,Error::DatabaseError,"查询置顶计划失败。"};
        QMap<QString,int> events;
        bool unchanged=false;
        while(q.next()){
            auto a=q.value(1).toString(),z=q.value(2).toString();
            if(q.value(0).toUInt()==noticeId.value_or(0)){
                unchanged=a==fields.start && z==fields.end;
                continue;
            }
            a=qMax(a,fields.start); z=qMin(z,fields.end);
            if(a<z){++events[a];--events[z];}
        }
        if(q.lastError().isValid()) return {std::nullopt,Error::DatabaseError,"读取置顶计划失败。"};
        q.finish();
        if(!q.exec("SELECT DATE_FORMAT(NOW(),'%Y-%m-%d %H:%i')")||!q.next())
            return {std::nullopt,Error::DatabaseError,"读取数据库时间失败。"};
        if(!unchanged && fields.end<=q.value(0).toString())
            return {std::nullopt,Error::InvalidInput,"置顶结束时间必须晚于当前时间。"};
        q.finish();
        int active=0;
        for(int delta:events) if((active+=delta)>=3)
            return {std::nullopt,Error::InvalidInput,"该时段已有 3 条公告同时置顶，请调整时间。"};
    }
    QString sql=noticeId?"UPDATE 公告信息表 SET ":"INSERT INTO 公告信息表 SET ";
    if(extended && noticeId)
        sql+="公告版本=公告版本+IF(BINARY 标题<>BINARY ? OR BINARY 正文<>BINARY ?,1,0),";
    sql+="标题=?,正文=?";
    if(extended && options) sql+=",置顶开始时间=?,置顶结束时间=?,发布部门=?,附件链接=?";
    sql+=noticeId?" WHERE 公告ID=?":",发布人ID=?";
    if(!q.prepare(sql)) return {std::nullopt,Error::DatabaseError,"准备保存公告失败"};
    if(extended && noticeId){q.addBindValue(heading);q.addBindValue(content);}
    q.addBindValue(heading);
    q.addBindValue(content);
    if(extended && options){
        q.addBindValue(pin?QVariant(fields.start+":00"):QVariant());
        q.addBindValue(pin?QVariant(fields.end+":00"):QVariant());
        q.addBindValue(fields.department.isEmpty()?QStringLiteral(""):fields.department);
        q.addBindValue(fields.links);
    }
    q.addBindValue(noticeId.value_or(current->id));
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "保存公告失败"};
    if (!noticeId) noticeId = q.lastInsertId().toUInt();
    q.finish();
    auto saved = readAnnouncements(noticeId);
    if (!saved.data) return {std::nullopt, saved.code, saved.message};
    if (saved.data->isEmpty()) return {std::nullopt, Error::NotFound, "未找到该公告"};
    if (!db.commit()) return {std::nullopt, Error::DatabaseError, "提交公告失败"};
    rollback.dismiss();
    return {saved.data->first(), Error::None, {}};
}

Result<Id> LibraryService::markNoticeRead(Id id,quint64 revision)
{
    if(!current || current->role!=Role::Reader) return {std::nullopt,Error::Forbidden,"请先登录读者账号"};
    QSqlQuery q(db);
    if(!q.prepare("INSERT INTO 公告阅读记录(公告ID,读者ID,已读版本) SELECT 公告ID,?,公告版本 FROM 公告信息表 "
                  "WHERE 公告ID=? AND 公告版本=? ON DUPLICATE KEY UPDATE 已读版本=GREATEST(已读版本,?)"))
        return {std::nullopt,Error::DatabaseError,"准备标记公告已读失败"};
    q.addBindValue(current->id); q.addBindValue(id); q.addBindValue(revision); q.addBindValue(revision);
    if(!q.exec()) return {std::nullopt,Error::DatabaseError,"保存公告阅读记录失败"};
    return {id,Error::None,{}};
}

Result<QList<NoticeInfo>> LibraryService::listAdminAnnouncements()
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录管理员账号"};
    return readAnnouncements();
}

Result<QList<NoticeInfo>> LibraryService::listAnnouncements()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    return readAnnouncements();
}

Result<QList<NoticeInfo>> LibraryService::readAnnouncements(std::optional<Id> noticeId)
{
    QSqlQuery q(db);
    const bool extended=upgraded(db);
    QString sql="SELECT n.公告ID,n.标题,n.正文,n.发布时间,n.发布人ID,a.姓名 ";
    if(extended) sql+=",DATE_FORMAT(n.置顶开始时间,'%Y-%m-%d %H:%i'),DATE_FORMAT(n.置顶结束时间,'%Y-%m-%d %H:%i'),"
        "n.发布部门,n.附件链接,n.公告版本,CASE WHEN n.置顶开始时间 IS NULL THEN '普通公告' "
        "WHEN NOW()<n.置顶开始时间 THEN '待置顶' WHEN NOW()<n.置顶结束时间 THEN '置顶中' ELSE '置顶已结束' END AS pin_state,"
        "NOT EXISTS(SELECT 1 FROM 公告阅读记录 m WHERE m.读者ID=? AND m.公告ID=n.公告ID AND m.已读版本=n.公告版本) ";
    sql+="FROM 公告信息表 n LEFT JOIN 管理员信息表 a ON a.管理员ID=n.发布人ID";
    if (noticeId) sql += " WHERE n.公告ID=?";
    sql+=" ORDER BY ";
    if(extended) sql+="CASE WHEN n.置顶开始时间<=NOW() AND NOW()<n.置顶结束时间 THEN n.置顶开始时间 END DESC,";
    if (!db.isOpen() || !q.prepare(sql+"n.发布时间 DESC,n.公告ID DESC"))
        return {std::nullopt, Error::DatabaseError, "准备查询公告失败"};
    if(extended) q.addBindValue(current->id);
    if (noticeId) q.addBindValue(*noticeId);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "查询公告失败"};
    QList<NoticeInfo> items;
    while (q.next()) {
        NoticeInfo item{q.value(0).toUInt(), q.value(1).toString(), q.value(2).toString(),
                        databaseTime(q.value(3)), std::nullopt, q.value(5).toString()};
        if (!q.isNull(4)) item.publisherId = q.value(4).toUInt();
        if(extended){
            item.options={q.value(6).toString(),q.value(7).toString(),q.value(8).toString(),q.value(9).toString()};
            item.revision=q.value(10).toULongLong();
            item.pinState=q.value(11).toString();
            item.unread=q.value(12).toBool();
        }
        items.append(item);
    }
    if (q.lastError().isValid()) return {std::nullopt, Error::DatabaseError, "读取公告失败"};
    return {items, Error::None, {}};
}
}
