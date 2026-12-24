#include "library.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
Result<ShelfResult> LibraryService::shelveCopy(const QString &barcode)
{
    return changeShelfStatus(barcode, true);
}

Result<ShelfResult> LibraryService::removeCopyFromShelf(const QString &barcode)
{
    return changeShelfStatus(barcode, false);
}

Result<ShelfResult> LibraryService::changeShelfStatus(const QString &barcode, bool shelving)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "只有馆员可以上下架"};
    QString code = barcode.trimmed();
    if (code.isEmpty() || code.size() > 50)
        return {std::nullopt, Error::InvalidInput, "请检查实体书条码"};
    if (waitlistPickupHours < 1)
        return {std::nullopt, Error::InvalidInput, "排队取书期限须大于零"};
    if (!db.isOpen())
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};

    // 先定位书目，事务内按书目、实体书的顺序加锁并重新核对条码。
    QSqlQuery lookup(db);
    if (!lookup.prepare("SELECT 书目ID FROM 实体书表 WHERE 唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备查询条码失败"};
    lookup.addBindValue(code);
    if (!lookup.exec())
        return {std::nullopt, Error::DatabaseError, "查询条码失败"};
    if (!lookup.next())
        return {std::nullopt, Error::NotFound, "未找到该条码对应的实体书"};
    Id id = lookup.value(0).toUInt();
    lookup.finish();
    if (!db.transaction())
        return {std::nullopt, Error::DatabaseError, "开启上下架事务失败"};
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 书名 FROM 图书信息表 WHERE 书目ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备锁定书目失败"};
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "锁定书目失败"};
    ShelfResult result;
    CopyInfo &copy = result.copy;
    copy.bookId = id;
    copy.title = q.value(0).toString();
    q.finish();

    if (!q.prepare("SELECT 该书目第几本ID,唯一条形码,馆藏位置,状态 FROM 实体书表 "
                   "WHERE 书目ID=? AND 唯一条形码=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备查询副本失败"};
    q.addBindValue(id);
    q.addBindValue(code);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "无法核对副本，请刷新"};
    copy.copyNo = q.value(0).toUInt();
    copy.barcode = q.value(1).toString();
    copy.location = q.value(2).toString();
    QString previous = q.value(3).toString();
    q.finish();
    if (shelving && previous != "待上架" && previous != "已下架")
        return {std::nullopt, Error::InvalidInput, "该册当前为" + previous + "，不能上架"};
    if (!shelving && previous != "在架")
        return {std::nullopt, Error::InvalidInput, "只有在架副本可以下架"};
    if (!q.prepare("SELECT 实体书ID FROM 借阅信息表 WHERE 实体书ID=? AND 实际归还时间 IS NULL" + lock))
        return {std::nullopt, Error::DatabaseError, "准备核对借阅失败"};
    q.addBindValue(code);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "查询借阅失败"};
    if (q.next())
        return {std::nullopt, Error::InvalidInput, "该册仍有未归还借阅"};
    if (q.lastError().isValid())
        return {std::nullopt, Error::DatabaseError, "读取借阅失败"};
    q.finish();

    auto expired = processExpiredReservations(id);
    if (!expired.data)
        return {std::nullopt, expired.code, expired.message};
    // 下架前先兑现排队名额。上架则等新名额加入后一起分配。
    if (!shelving) {
        auto allocated = allocateWaitlist(id);
        if (!allocated.data)
            return {std::nullopt, allocated.code, allocated.message};
    }
    copy.status = shelving ? "在架" : "已下架";
    if (!q.prepare("UPDATE 实体书表 SET 状态=?,该状态时间=CURRENT_TIMESTAMP "
                   "WHERE 书目ID=? AND 唯一条形码=? AND 状态=?"))
        return {std::nullopt, Error::DatabaseError, "准备修改副本失败"};
    q.addBindValue(copy.status);
    q.addBindValue(id);
    q.addBindValue(code);
    q.addBindValue(previous);
    if (!q.exec() || q.numRowsAffected() != 1)
        return {std::nullopt, Error::DatabaseError, "副本状态已变化，请刷新"};

    QString sql = shelving
        ? "UPDATE 图书信息表 SET 未上架数=未上架数-1,可借出数=可借出数+1 WHERE 书目ID=? AND 未上架数>0"
        : "UPDATE 图书信息表 SET 可借出数=可借出数-1,未上架数=未上架数+1 WHERE 书目ID=? AND 可借出数>0";
    if (!q.prepare(sql))
        return {std::nullopt, Error::DatabaseError, "准备修改库存失败"};
    q.addBindValue(id);
    if (!q.exec())
        return {std::nullopt, Error::DatabaseError, "修改库存失败"};
    if (q.numRowsAffected() != 1) {
        if (!shelving)
            return {std::nullopt, Error::InvalidInput, "没有多余的可借名额，下架会影响预约取书"};
        return {std::nullopt, Error::DatabaseError, "请检查未上架数"};
    }
    if (shelving) {
        auto allocated = allocateWaitlist(id);
        if (!allocated.data)
            return {std::nullopt, allocated.code, allocated.message};
        auto sent = notifyArrivals(id, copy.title);
        if (!sent.data)
            return {std::nullopt, sent.code, sent.message};
    }
    if (!q.prepare("SELECT b.*,c.该状态时间 FROM 图书信息表 b JOIN 实体书表 c ON b.书目ID=c.书目ID "
                   "WHERE b.书目ID=? AND c.唯一条形码=?"))
        return {std::nullopt, Error::DatabaseError, "准备读取上下架结果失败"};
    q.addBindValue(id);
    q.addBindValue(code);
    if (!q.exec() || !q.next())
        return {std::nullopt, Error::DatabaseError, "读取上下架结果失败"};
    copy.statusAt = databaseTime(q.value("该状态时间"));
    result.inventory = readBookCard(q).inventory;
    q.finish();
    if (!db.commit())
        return {std::nullopt, Error::DatabaseError, "提交上下架事务失败"};
    rollback.dismiss();
    return {result, Error::None, {}};
}
}
