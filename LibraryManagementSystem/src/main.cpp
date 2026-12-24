#include "main_window.h"

#include <QApplication>
#include <QQuickStyle>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("中山大学图书馆");
    app.setStyle("Fusion");
    QQuickStyle::setStyle("Basic");
    app.setOrganizationName("SYSU Library");
    MainWindow window;
    window.showMaximized();
    return app.exec();
}
