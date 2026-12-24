#pragma once
#include <QWidget>
class ICoreWebView2Controller;
class ICoreWebView2;

// This child window contains only the original particle canvas, never reader data.
class ParticleLayer final : public QWidget {
    Q_OBJECT
public:
    explicit ParticleLayer(QWidget *);
    ~ParticleLayer() override;
    void setScene(QString name,bool day);
    bool available() const {return ready;}
signals:
    void availabilityChanged();
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    void initialize();
    void updateArea();
    QString scene;
    bool light=false,started=false,ready=false;
    ICoreWebView2Controller *controller=nullptr;
    ICoreWebView2 *web=nullptr;
};
