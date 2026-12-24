#include "library.h"
#include "reader_password.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace library {
namespace {
bool validProfile(const QString &name, const QString &type)
{
    return !name.trimmed().isEmpty() && name.trimmed().toUcs4().size() <= 50
        && (type == "学生" || type == "教职工");
}
}

Result<QList<ReaderIdentity>> LibraryService::searchReaders(const QString &keyword)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    QSqlQuery q(db);
    const QString term = keyword.trimmed().isEmpty() ? QStringLiteral("") : keyword.trimmed();
    if (!db.isOpen() || !q.prepare("SELECT 读者ID,学号或工号,姓名,账号状态,读者类型 FROM 读者信息表 "
                                   "WHERE INSTR(学号或工号,?)>0 OR INSTR(姓名,?)>0 "
                                   "ORDER BY (学号或工号=?) DESC,读者ID DESC"))
        return {std::nullopt, Error::DatabaseError, "无法准备读者查询"};
    q.addBindValue(term);
    q.addBindValue(term);
    q.addBindValue(term);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "读者查询失败"};
    QList<ReaderIdentity> list;
    while (q.next())
        list.append(ReaderIdentity{q.value(0).toUInt(), q.value(1).toString(), q.value(2).toString(),
                                  q.value(3).toString(), q.value(4).toString()});
    if (q.lastError().isValid()) return {std::nullopt, Error::DatabaseError, "读取读者失败"};
    return {list, Error::None, {}};
}

Result<Id> LibraryService::registerReader(const QString &account, const QString &name,
                                          const QString &type, const QString &password)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    const auto number = account.trimmed();
    if (number.isEmpty() || number.size() > 32 || !validProfile(name, type))
        return {std::nullopt, Error::InvalidInput, "请填写学号或工号（最多 32 字）、姓名（最多 50 字）并选择类型。"};
    if (password.trimmed().isEmpty() || password.size() > 128)
        return {std::nullopt, Error::InvalidInput, "初始密码不能为空，最多 128 个字符。"};
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("INSERT INTO 读者信息表 (学号或工号,姓名,读者类型,密码,账号状态) "
                                   "VALUES (?,?,?,?,'正常')"))
        return {std::nullopt, Error::DatabaseError, "无法准备读者登记"};
    q.addBindValue(number);
    q.addBindValue(name.trimmed());
    q.addBindValue(type);
    q.addBindValue(encodeReaderPassword(password));
    if (!q.exec()) {
        const auto code = q.lastError().nativeErrorCode();
        if (code == "1062")
            return {std::nullopt, Error::DuplicateRequest, "该学号或工号已登记。"};
        return {std::nullopt, Error::DatabaseError, "登记失败，请检查数据库连接和字段长度。"};
    }
    return {q.lastInsertId().toUInt(), Error::None, {}};
}

Result<Id> LibraryService::updateReader(const ReaderIdentity &original, const QString &name,
                                        const QString &type, const QString &status)
{
    if (!current || current->role != Role::Admin)
        return {std::nullopt, Error::Forbidden, "请先登录馆员账号"};
    if (!original.readerId || !validProfile(name, type) || (status != "正常" && status != "停用"))
        return {std::nullopt, Error::InvalidInput, "请核对姓名（1 至 50 字）、类型和账号状态。"};
    // 用原资料作更新条件，避免覆盖另一位馆员刚保存的修改。
    QSqlQuery q(db);
    if (!db.isOpen() || !q.prepare("UPDATE 读者信息表 SET 姓名=?,读者类型=?,账号状态=? "
                                   "WHERE 读者ID=? AND 学号或工号=? AND 姓名=? AND 读者类型=? AND 账号状态=?"))
        return {std::nullopt, Error::DatabaseError, "无法准备资料更新"};
    q.addBindValue(name.trimmed());
    q.addBindValue(type);
    q.addBindValue(status);
    q.addBindValue(original.readerId);
    q.addBindValue(original.accountNo);
    q.addBindValue(original.name);
    q.addBindValue(original.readerType);
    q.addBindValue(original.accountStatus);
    if (!q.exec()) return {std::nullopt, Error::DatabaseError, "保存读者资料失败"};
    if (q.numRowsAffected() != 1)
        return {std::nullopt, Error::Mismatch, "读者资料已变化，请返回并刷新后再操作。"};
    return {original.readerId, Error::None, {}};
}
}
