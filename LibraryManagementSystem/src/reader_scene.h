#pragma once
#include "library.h"
#include <QWidget>
#include <QVariantMap>

class MainWindow;
class QQuickWidget;
class QPushButton;
class ParticleLayer;

class ReaderScene final : public QWidget {
    Q_OBJECT
    Q_PROPERTY(bool particleReady READ particleReady NOTIFY particleChanged)
public:
    ReaderScene(MainWindow *, QPushButton *);
    void start(bool search=false);
    void open(library::Id id);
    void signIn();
    bool particleReady() const;
    Q_INVOKABLE QVariantMap request(const QString &operation,const QVariantMap &args);
    Q_INVOKABLE bool light() const;
    Q_INVOKABLE void toggleTheme();
    Q_INVOKABLE void particles(QString scene,bool day);
    Q_INVOKABLE void exitReader(bool logged);
    Q_INVOKABLE void reconnect();
    Q_INVOKABLE bool connectionLost() const;
    Q_INVOKABLE QString authenticate(QString account,QString password);
signals:
    void particleChanged();
private:
    QVariantMap dispatch(const QString &operation,const QVariantMap &args);
    QVariantMap staffRequest(const QString &operation,const QVariantMap &args);
    void enter(QString page,int id=0);
    MainWindow *host;
    QPushButton *toggle;
    QQuickWidget *quick;
    ParticleLayer *layer;
    bool writing=false;
};
