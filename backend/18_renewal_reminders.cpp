#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
Result<RenewalReceipt> LibraryService::renewMyLoan(Id loanId)
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    if (!loanId) return {std::nullopt, Error::InvalidInput, "请选择借阅记录"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("SELECT 实体书ID FROM 借阅信息表 WHERE 借阅ID=? AND 读者ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备查询本人借阅失败"};
    q.addBindValue(loanId);
    q.addBindValue(current->id);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "查询本人借阅失败"};
    if (!q.isValid()) return {std::nullopt, Error::NotFound, "未找到本人的借阅"};
    QString barcode = q.value(0).toString();
    q.finish();

    // 与排队、归还使用相同的书目锁。拿到锁后重新检查原借阅，防止旧页面续借下一笔。
    auto copy = lockLoanCopy(barcode);
    if (!copy.data) return {std::nullopt, copy.code, copy.message};
    auto rollback = qScopeGuard([&]{ db.rollback(); });
    auto reader = readReaderStatus(current->id);
    if (!reader.data) return {std::nullopt, reader.code, reader.message};
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 实际归还时间,应还时间<CURRENT_TIMESTAMP,续借次数 FROM 借阅信息表 "
                   "WHERE 借阅ID=? AND 读者ID=? AND 实体书ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备复核借阅失败"};
    q.addBindValue(loanId);
    q.addBindValue(current->id);
    q.addBindValue(barcode);
    if (!q.exec() || !q.next()) return {std::nullopt, Error::DatabaseError, "复核借阅失败"};
    if (!q.isNull(0)) return {std::nullopt, Error::AlreadyProcessed, "这笔借阅已归还"};
    if (q.value(1).toBool()) return {std::nullopt, Error::LoanOverdue, "本书已逾期，请尽快归还"};
    if (q.value(2).toInt()) return {std::nullopt, Error::AlreadyProcessed, "每笔借阅仅可续借一次"};
    q.finish();
    if (copy.data->status != "已借出")
        return {std::nullopt, Error::CopyUnavailable, "副本状态异常，请联系馆员"};
    // 续借不新增在借册数，已借满仍可续借。
    if (reader.data->restriction != Error::None && reader.data->restriction != Error::LimitReached)
        return {std::nullopt, reader.data->restriction, reader.data->reason};
    if (!q.prepare("SELECT w.排队ID FROM 排队信息表 w JOIN 读者信息表 u ON u.读者ID=w.读者ID "
                   "WHERE w.书目ID=? AND w.排队状态='排队中' AND u.账号状态='正常' LIMIT 1" + lock))
        return {std::nullopt, Error::DatabaseError, "准备核对排队失败"};
    q.addBindValue(copy.data->bookId);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "查询排队失败"};
    if (q.next()) return {std::nullopt, Error::WaitlistActive, "本书有人排队，不能续借"};
    if (q.lastError().isValid()) return {std::nullopt, Error::DatabaseError, "读取排队失败"};
    q.finish();
    QString due = "DATE_ADD(应还时间,INTERVAL ? DAY)";
    if (!q.prepare("UPDATE 借阅信息表 SET 应还时间=" + due + ",续借次数=1 WHERE 借阅ID=? "
                   "AND 读者ID=? AND 实际归还时间 IS NULL AND 应还时间>=CURRENT_TIMESTAMP AND 续借次数=0"))
        return {std::nullopt, Error::DatabaseError, "准备续借失败"};
    q.addBindValue(reader.data->days);
    q.addBindValue(loanId);
    q.addBindValue(current->id);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "保存续借失败"};
    if (q.numRowsAffected()!=1) return {std::nullopt, Error::AlreadyProcessed, "借阅状态已变化，请刷新"};
    if (!q.prepare("SELECT 应还时间,续借次数 FROM 借阅信息表 WHERE 借阅ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备续借回执失败"};
    q.addBindValue(loanId);
    if (!q.exec() || !q.next()) return {std::nullopt, Error::DatabaseError, "读取续借回执失败"};
    RenewalReceipt result{loanId,databaseTime(q.value(0)),q.value(1).toInt()};
    q.finish();
    if (!result.dueAt.isValid() || !db.commit())
        return {std::nullopt, Error::DatabaseError, "提交续借失败"};
    rollback.dismiss();
    return {result, Error::None, {}};
}

Result<ReminderReceipt> LibraryService::sendOverdueReminder(Id loanId)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "仅管理员可以发送逾期提醒"};
    if (!loanId) return {std::nullopt, Error::InvalidInput, "请选择借阅记录"};
    if (!db.isOpen() || !db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启提醒事务失败"};
    auto rollback = qScopeGuard([&]{ db.rollback(); });
    QSqlQuery q(db);
    // 先锁定这一笔借阅，两个馆员同时操作也只能发一条。
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 读者ID,实体书ID,应还时间,实际归还时间,应还时间<CURRENT_TIMESTAMP "
                   "FROM 借阅信息表 WHERE 借阅ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备核对逾期记录失败"};
    q.addBindValue(loanId);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "核对逾期记录失败"};
    if (!q.isValid()) return {std::nullopt, Error::NotFound, "未找到借阅"};
    if (!q.isNull(3)) return {std::nullopt, Error::AlreadyProcessed, "书已归还，无需提醒"};
    if (!q.value(4).toBool()) return {std::nullopt, Error::InvalidInput, "尚未逾期"};
    Id readerId = q.value(0).toUInt();
    QString barcode = q.value(1).toString();
    QString due = databaseTime(q.value(2)).toString("yyyy-MM-dd HH:mm:ss");
    q.finish();
    QString next = "DATE_ADD(发送时间,INTERVAL 24 HOUR)";
    if (!q.prepare("SELECT " + next + " FROM 个人消息表 WHERE 关联借阅ID=? AND 消息类型='逾期提醒' "
                   "AND " + next + ">CURRENT_TIMESTAMP ORDER BY 发送时间 DESC LIMIT 1"))
        return {std::nullopt, Error::DatabaseError, "准备查询上次提醒失败"};
    q.addBindValue(loanId);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "查询上次提醒失败"};
    if (q.next())
        return {std::nullopt, Error::DuplicateRequest, "本笔借阅已提醒，下次可提醒时间为 "
                + databaseTime(q.value(0)).toString("yyyy-MM-dd HH:mm:ss")};
    if (q.lastError().isValid()) return {std::nullopt, Error::DatabaseError, "读取上次提醒失败"};
    q.finish();
    if (!q.prepare("SELECT b.书目ID,b.书名 FROM 实体书表 c JOIN 图书信息表 b ON b.书目ID=c.书目ID WHERE c.唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备读取逾期书目失败"};
    q.addBindValue(barcode);
    if (!q.exec() || !q.next()) return {std::nullopt, Error::DatabaseError, "读取逾期书目失败"};
    PersonalMessage message;
    message.type = "逾期提醒";
    message.title = "借阅已逾期，请尽快归还";
    message.bookId = q.value(0).toUInt();
    message.loanId = loanId;
    message.body = QString("《%1》（条码 %2）应于 %3 前归还，现已逾期。请尽快还书。如已被禁借，还书后仍须联系管理员解封。")
                       .arg(q.value(1).toString(), barcode, due);
    q.finish();
    auto sent = sendPersonalMessage(readerId,message);
    if (!sent.data) return {std::nullopt,sent.code,sent.message};
    if (!q.prepare("SELECT 发送时间," + next + " FROM 个人消息表 WHERE 消息ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备提醒回执失败"};
    q.addBindValue(*sent.data);
    if (!q.exec() || !q.next()) return {std::nullopt, Error::DatabaseError, "读取提醒回执失败"};
    ReminderReceipt result{loanId,databaseTime(q.value(0)),databaseTime(q.value(1))};
    q.finish();
    if (!db.commit()) return {std::nullopt, Error::DatabaseError, "提交提醒失败"};
    rollback.dismiss();
    return {result, Error::None, {}};
}

Result<Id> LibraryService::deleteAnnouncement(Id noticeId)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "仅管理员可以删除公告"};
    if (!noticeId) return {std::nullopt, Error::InvalidInput, "请选择公告"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("DELETE FROM 公告信息表 WHERE 公告ID=?"))
        return {std::nullopt, Error::DatabaseError, "准备删除公告失败"};
    q.addBindValue(noticeId);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "删除公告失败"};
    if (q.numRowsAffected()!=1) return {std::nullopt, Error::NotFound, "公告不存在或已删除"};
    return {noticeId, Error::None, {}};
}
}
