#include "library.h"
#include "reader_password.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <QUuid>
#include <QVariant>
#include <QTimeZone>

namespace library {
// 根据配置连接 MySQL，成功时返回连接，失败时返回提示。
Result<QSqlDatabase> openDatabase(const DbConfig &config)
{
    if (config.host.trimmed().isEmpty() || config.database.trimmed().isEmpty()
        || config.user.trimmed().isEmpty() || config.port < 1 || config.port > 65535) {
        return {std::nullopt, Error::InvalidInput, "请核对数据库连接参数"};
    }
    if (!QSqlDatabase::isDriverAvailable("QMYSQL")) {
        return {std::nullopt, Error::DriverMissing, "未找到 Qt 的 QMYSQL 驱动"};
    }

    // Qt 按名字管理连接。QUuid 会生成一个新的连接名，避免覆盖已有连接。
    QString connectionName = QUuid::createUuid().toString();
    QSqlDatabase db = QSqlDatabase::addDatabase("QMYSQL", connectionName);
    db.setHostName(config.host);
    db.setPort(config.port);
    db.setDatabaseName(config.database);

    if (db.open(config.user, config.password)) {
        // 本馆 DATETIME 按北京时间存储。只设置当前连接，不调整全局时区。
        if (!QSqlQuery(db).exec("SET SESSION time_zone = '+08:00'")) {
            db.close();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connectionName);
            return {std::nullopt, Error::DatabaseError, "无法设置图书馆数据库时区"};
        }
        auto initial = LibraryService(db).startReservationMaintenance();
        if (!initial.data) qWarning() << initial.message;
        return {db, Error::None, QString()};
    }

    // 打开失败时，先释放变量中的连接，再把它从 Qt 的连接列表移除。
    const QSqlError failure = db.lastError();
    const QString code = failure.nativeErrorCode();
    QString message;
    if (code == "1045") {
        message = "MySQL 1045：数据库账号认证失败。请核对数据库用户及其密码，或该账号的本机登录权限。";
    } else if (code == "1049") {
        message = QString("MySQL 1049：数据库“%1”不存在，请核对库名或先建库。").arg(config.database);
    } else if (code == "1044") {
        message = QString("MySQL 1044：账号无权访问数据库“%1”。").arg(config.database);
    } else if (code == "2002" || code == "2003") {
        message = "无法连接 MySQL 服务，请核对主机、端口和服务状态。";
    } else {
        const QString detail = failure.databaseText().trimmed();
        message = QString("数据库连接失败（MySQL 错误码 %1）%2")
            .arg(code.isEmpty() ? "未知" : code,
                 detail.isEmpty() ? QString() : QString("：%1").arg(detail));
    }
    qWarning() << "openDatabase" << code;
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName);
    return {std::nullopt, Error::DatabaseError, message};
}

// DATETIME 没有时区。保留原钟面，修正驱动附带的 UTC 标记，避免显示时再加八小时。
QDateTime LibraryService::databaseTime(const QVariant &value) const
{
    auto time = value.toDateTime();
    if (!time.isValid()) return {};
    const auto zone = QTimeZone::fromSecondsAheadOfUtc(8*3600);
    return QDateTime(time.date(), time.time(), zone);
}

// 新申请在事务内重新核对账号。账号停用与逾期禁借分别处理。
Result<Id> LibraryService::requireActiveReader()
{
    if (!current || current->role != Role::Reader)
        return {std::nullopt, Error::Forbidden, "请先登录读者账号"};
    QSqlQuery q(db);
    QString lock = " FOR UPDATE";
    if (!q.prepare("SELECT 账号状态 FROM 读者信息表 WHERE 读者ID=?" + lock))
        return {std::nullopt, Error::DatabaseError, "准备检查读者账号失败"};
    q.addBindValue(current->id);
    if (!q.exec() || (!q.next() && q.lastError().isValid()))
        return {std::nullopt, Error::DatabaseError, "检查读者账号失败"};
    if (!q.isValid() || q.value(0).toString()!="正常")
        return {std::nullopt, Error::Forbidden, "账号已停用，无法提交新申请"};
    return {current->id, Error::None, {}};
}

// 根据学号或工号查找读者，核对密码和账号状态后保存登录身份。
Result<Session> LibraryService::loginReader(const QString &accountNo, const QString &password)
{
    logout();  // 开始新的登录时清除上一次的身份。
    QString account = accountNo.trimmed();
    if (account.isEmpty() || password.isEmpty()) {
        return {std::nullopt, Error::InvalidInput, "请输入学号或工号及密码"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    // prepare 准备 SQL。addBindValue 把账号传给问号占位符。
    QSqlQuery query(db);
    if (!query.prepare("SELECT 读者ID, 姓名, 密码, 读者类型, 账号状态 "
                       "FROM 读者信息表 WHERE 学号或工号 = ?")) {
        qWarning() << "loginReader prepare" << query.lastError().nativeErrorCode();
        return {std::nullopt, Error::DatabaseError, "查询账户失败"};
    }
    query.addBindValue(account);
    if (!query.exec()) {
        qWarning() << "loginReader exec" << query.lastError().nativeErrorCode();
        return {std::nullopt, Error::DatabaseError, "查询账户失败"};
    }

    // next() 读到第一行后，才可以用 value("列名") 读取这一行的数据。
    if (!query.next()) {
        if (query.lastError().isValid()) {
            return {std::nullopt, Error::DatabaseError, "读取账户失败"};
        }
        return {std::nullopt, Error::WrongPasswordOrAccount, "账号或密码错误"};
    }
    if (!matchesReaderPassword(query.value("密码").toString(), password)) {
        return {std::nullopt, Error::WrongPasswordOrAccount, "账号或密码错误"};
    }
    if (query.value("账号状态").toString() != "正常") {
        return {std::nullopt, Error::Forbidden, "账号已停用，请到柜台处理"};
    }

    // 检查全部通过后，把读者身份存到 current 并返回给前端。
    Session reader;
    reader.role = Role::Reader;
    reader.id = query.value("读者ID").toUInt();
    reader.name = query.value("姓名").toString();
    reader.readerType = query.value("读者类型").toString();
    current = reader;
    return {reader, Error::None, QString()};
}

// 根据管理员编号查找账号，核对密码后保存登录身份。
Result<Session> LibraryService::loginAdmin(Id adminId, const QString &password)
{
    logout();
    if (adminId == 0 || password.isEmpty()) {
        return {std::nullopt, Error::InvalidInput, "请输入管理员编号及密码"};
    }
    if (!db.isOpen()) {
        return {std::nullopt, Error::DatabaseError, "数据库尚未连接"};
    }

    // 管理员编号是整数。查询时直接把它绑定给 SQL 的问号。
    QSqlQuery query(db);
    if (!query.prepare("SELECT 管理员ID, 姓名, 密码 FROM 管理员信息表 WHERE 管理员ID = ?")) {
        qWarning() << "loginAdmin prepare" << query.lastError().nativeErrorCode();
        return {std::nullopt, Error::DatabaseError, "查询账户失败"};
    }
    query.addBindValue(adminId);
    if (!query.exec()) {
        qWarning() << "loginAdmin exec" << query.lastError().nativeErrorCode();
        return {std::nullopt, Error::DatabaseError, "查询账户失败"};
    }

    // 没有查询结果或密码不匹配时，直接返回登录失败。
    if (!query.next()) {
        if (query.lastError().isValid()) {
            return {std::nullopt, Error::DatabaseError, "读取账户失败"};
        }
        return {std::nullopt, Error::WrongPasswordOrAccount, "账号或密码错误"};
    }
    if (query.value("密码").toString() != password) {
        return {std::nullopt, Error::WrongPasswordOrAccount, "账号或密码错误"};
    }

    // 保存管理员身份，供后续管理功能判断权限。
    Session admin;
    admin.role = Role::Admin;
    admin.id = query.value("管理员ID").toUInt();
    admin.name = query.value("姓名").toString();
    current = admin;
    return {admin, Error::None, QString()};
}

// reset() 清空当前身份，退出后 current 为空。
void LibraryService::logout()
{
    current.reset();
    clearKioskPreview();
}

}
