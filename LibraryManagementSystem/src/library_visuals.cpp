#include "library_visuals.h"
#include <QApplication>
#include <QPainter>
#include <QRandomGenerator>
#include <QTimer>
#include <QWidget>
#include <cmath>

namespace {
class Atrium final : public QWidget {
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto paper = palette().color(QPalette::Window);
        auto ink = palette().color(QPalette::WindowText);
        p.fillRect(rect(), paper);
        p.scale(width()/1600., height()/900.);
        auto pen = [&](int a, double w = 1.) { ink.setAlpha(a); p.setPen(QPen(ink,w)); };
        for (int side = 0; side < 2; ++side) {
            p.save();
            if (side) { p.translate(1600,0); p.scale(-1,1); }
            QRandomGenerator rng(751+side);
            // 两侧书架投向同一消失点，远处逐渐隐入中央留白。
            for (int i = 0; i < 11; ++i) {
                double a = std::pow(.856,i), b = a*.856;
                auto pt = [](double d, double y) { return QPointF(800-840*d,450+y*d); };
                pen(int(115*a),2*a);
                p.drawLine(pt(a,-965),pt(a,965));
                for (int y = -960; y < 960; y+=120) {
                    pen(int(118*a),1.6);
                    p.drawLine(pt(a,y),pt(b,y));
                    pen(int(62*a));
                    p.drawLine(pt(a,y+7),pt(b,y+7));
                    for (double x=b; x<a; ) {
                        double next = qMin(a,x+a*(.009+rng.generateDouble()*.016));
                        int top = y+14+rng.bounded(35);
                        pen(int(a*rng.bounded(32,115)));
                        p.drawPolyline(QPolygonF{pt(x,y+116),pt(x,top),pt(next,top),pt(next,y+116)});
                        p.drawLine(pt(x,top+11),pt(next,top+11));
                        x=next;
                    }
                }
            }
            p.restore();
        }
        QRadialGradient fade(800,450,790);
        fade.setColorAt(0,paper);
        fade.setColorAt(.37,paper);
        auto transparent = paper;
        transparent.setAlpha(10);
        fade.setColorAt(1,transparent);
        p.fillRect(QRect(0,0,1600,900),fade);
        pen(38);
        for (int x=-1200;x<=2800;x+=120)
            p.drawLine(QPointF(800+(x-800)*.08,630),QPointF(x,900));
        for (int i=1;i<=16;++i) {
            double t=std::pow(i/16.,2);
            p.drawLine(QPointF(635-720*t,630+265*t),QPointF(965+720*t,630+265*t));
        }
        pen(105);
        p.drawLine(800,90,800,250);
        p.drawLine(800,650,800,790);
    }
};

class Globe final : public QWidget {
    double phase = 0;
    QTimer timer;
public:
    Globe() {
        setMinimumWidth(160);
        connect(&timer,&QTimer::timeout,this,[this]{ phase+=.006; update(); });
    }
    void showEvent(QShowEvent *) override { timer.start(50); }
    void hideEvent(QHideEvent *) override { timer.stop(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(width()/2.,height()/2.);
        const double r = qMin(width(),height())*.42;
        auto c = palette().color(QPalette::WindowText);
        c.setAlpha(46);
        p.setPen(c);
        p.drawLine(QPointF(-r*1.18,0),QPointF(r*1.18,0));
        p.drawLine(QPointF(0,-r*1.34),QPointF(0,r*1.34));
        p.rotate(-19);
        p.drawEllipse(QPointF(),r*1.19,r*.35);
        QRandomGenerator rng(127);
        for (int i=0;i<3400;++i) {
            double y=rng.generateDouble()*2-1, angle=rng.generateDouble()*6.283+phase;
            double ring=std::sqrt(1-y*y), z=ring*std::sin(angle);
            double radius=r*(i%5 ? 1. : rng.generateDouble());
            c.setAlpha(int(90+65*z));
            p.setPen(QPen(c,1.25+.55*z));
            p.drawPoint(QPointF(radius*ring*std::cos(angle),radius*y));
        }
    }
};
}
QWidget *createAtrium() { return new Atrium; }
QWidget *createGlobe() { return new Globe; }

void applyLibraryTheme(bool light)
{
    QString bg = light ? "#f7f7f5" : "#080808", fg = light ? "#151515" : "#f5f5f2";
    QString rule = light ? "#b9bab8" : "#444444", muted = light ? "#575757" : "#aeaeab";
    QString soft = light ? "#e9e9e6" : "#1b1b1b";
    QPalette palette;
    for (auto role : {QPalette::Window, QPalette::Base, QPalette::Button, QPalette::HighlightedText})
        palette.setColor(role,QColor(bg));
    for (auto role : {QPalette::WindowText,QPalette::Text,QPalette::ButtonText,QPalette::Highlight})
        palette.setColor(role,QColor(fg));
    palette.setColor(QPalette::PlaceholderText,QColor(muted));
    palette.setColor(QPalette::AlternateBase,QColor(soft));
    qApp->setPalette(palette);
    qApp->setStyleSheet(QString(R"(
        QWidget { color:%2; font:14px "Microsoft YaHei"; selection-background-color:%2; selection-color:%1; }
        QDialog, QMainWindow, QMenu, QComboBox QAbstractItemView { background:%1; }
        QDialog { border-left:4px solid %2; }
        QDialog QLabel, QMessageBox QLabel { font-size:15px; }
        QGroupBox, QScrollArea { border:none; margin:0; padding:0; }
        QLabel#hero, QLabel#heading, QLabel#motto { font:36px "SimSun"; letter-spacing:3px; }
        QLabel#hero { font-size:56px; letter-spacing:10px; }
        QLabel#motto { font-size:29px; }
        QLabel#brand { font:19px "Georgia"; letter-spacing:3px; }
        QLabel#small, QLabel#status { color:%4; font-size:12px; }
        QLabel#small { font-family:"Georgia","Microsoft YaHei"; letter-spacing:2px; }
        QLabel#feature { font:19px "SimSun"; }
        QWidget#rail { border-right:1px solid %3; }
        QWidget#rule { border-top:1px solid %3; }
        QLineEdit,QComboBox,QSpinBox { background:%1; border:1px solid %3; padding:7px 10px; min-height:22px; }
        QLineEdit#search { border:none; border-bottom:1px solid %2; font-size:17px; padding:10px 2px; }
        QLineEdit:focus,QComboBox:focus,QPlainTextEdit:focus { border-color:%2; }
        QLineEdit:read-only { color:%4; background:%5; }
        QListWidget,QTableWidget,QPlainTextEdit { border:1px solid %3; background:%1; padding:6px; gridline-color:%3; }
        QPlainTextEdit { padding:16px; font-size:16px; }
        QListWidget::item { padding:13px 9px; border-bottom:1px solid %3; }
        QListWidget::item:hover { background:%5; }
        QListWidget::item:selected, QTableWidget::item:selected { background:%2; color:%1; }
        QHeaderView::section { background:%5; color:%2; border:none; padding:6px; }
        QSplitter::handle { background:%1; width:12px; }
        QPushButton { border:1px solid %3; padding:8px 14px; min-height:20px; background:%1; }
        QPushButton:focus { border-color:%2; }
        QPushButton:hover,QPushButton#primary { color:%1; background:%2; border-color:%2; }
        QPushButton#primary:hover { background:%4; }
        QPushButton:disabled, QPushButton#primary:disabled { color:%4; background:%5; border-color:%3; }
        QPushButton#link, QPushButton#role { background:transparent; border:none; color:%4; }
        QPushButton#role { font:23px "SimSun"; letter-spacing:5px; padding:12px 22px; }
        QPushButton#link:hover,QPushButton#link:focus,QPushButton#role:hover,QPushButton#role:focus { color:%2; border-bottom:1px solid %2; }
        QPushButton#nav { text-align:left; border:none; border-left:4px solid transparent; color:%4; padding:6px 18px; font-size:15px; }
        QPushButton#nav:hover, QPushButton#nav:focus { background:%5; color:%2; }
        QPushButton#nav:checked { border-left:4px solid %2; color:%2; border-bottom:1px solid %3; }
        QPushButton#theme { border:1px solid %2; border-radius:20px; padding:0; font:23px "Segoe UI Symbol"; }
        QScrollBar:vertical { background:%1; width:8px; }
        QScrollBar::handle:vertical { background:%3; min-height:26px; }
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical { height:0; }
    )").arg(bg,fg,rule,muted,soft));
}
