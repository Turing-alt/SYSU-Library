#include "kiosk_window.h"
#include <QApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("中山大学图书馆 · 自助借还");
    app.setStyle("Fusion");

    library::Result<QSqlDatabase> result;
    library::DbConfig config;
    config.host = qEnvironmentVariable("LIBRARY_DB_HOST", "127.0.0.1");
    config.port = qEnvironmentVariable("LIBRARY_DB_PORT", "3306").toInt();
    config.database = qEnvironmentVariable("LIBRARY_DB_NAME", "图书馆管理系统");
    config.user = qEnvironmentVariable("LIBRARY_DB_USER", "root");
    config.password = qEnvironmentVariable("LIBRARY_DB_PASSWORD");
    bool prompt = !qEnvironmentVariableIsSet("LIBRARY_DB_PASSWORD");
    do {
        if (prompt) {
            bool accepted = false;
            config.password = QInputDialog::getText(nullptr, "连接图书馆数据库",
                QString("请输入 %1@%2 的 MySQL 密码").arg(config.user, config.host),
                QLineEdit::Password, {}, &accepted);
            if (!accepted) return 0;
        }
        result = library::openDatabase(config);
        if (result.data || result.code != library::Error::DatabaseError) break;
        if (QMessageBox::warning(nullptr, "无法连接 MySQL", result.message,
            QMessageBox::Retry | QMessageBox::Cancel) != QMessageBox::Retry) return 1;
        prompt = true;
    } while (true);
    if (!result.data) {
        QMessageBox::critical(nullptr, "自助机启动失败", result.message);
        return 1;
    }
    const QString connection = result.data->connectionName();
    int status;
    {
        KioskWindow window(*result.data);
        window.showMaximized();
        status = app.exec();
    }
    result.data.reset();
    QSqlDatabase::removeDatabase(connection);
    return status;
}
