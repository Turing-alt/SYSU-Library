#include "artwork.h"
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <cmath>

namespace {
void bookMark(QPainter &p)
{
    for (int sign : {-1,1}) {
        p.save();
        p.translate(12,0);
        p.scale(sign,1);
        QPainterPath a({0,19});
        a.cubicTo(2,16,5,15,8,15);
        a.lineTo(8,3);
        a.cubicTo(5,3,2,4,0,7);
        a.closeSubpath();
        p.drawPath(a);
        QPainterPath b({10.5,6});
        b.lineTo(10.5,18);
        b.quadTo(5,17,0,21);
        p.drawPath(b);
        p.restore();
    }
}

QPixmap glyph(Mark shape, QColor color)
{
    QPixmap img(96,96);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.scale(4,4);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color,1.55,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    switch (shape) {
    case Mark::Book: bookMark(p); break;
    case Mark::Borrow:
    case Mark::Return:
        p.drawRoundedRect(QRectF(3,3,13,18),2,2);
        p.drawLine(3,17,16,17);
        p.drawLine(6,3,6,11);
        if (shape==Mark::Return) { p.translate(33,0); p.scale(-1,1); }
        p.drawLine(11,10,22,10);
        p.drawLine(19,7,22,10);
        p.drawLine(19,13,22,10);
        break;
    case Mark::Card:
        p.drawRoundedRect(QRectF(2,4,20,16),2,2);
        p.drawEllipse(QPointF(8,10),2,2);
        p.drawArc(QRectF(4.5,13.5,7,5),15*16,150*16);
        p.drawLine(14,10,18,10);
        p.drawLine(14,14,17,14);
        break;
    case Mark::Barcode:
        for (int i=0;i<4;++i) {
            p.drawLine(2,8,2,4);
            p.drawLine(2,4,6,4);
            if (i%2==0) {p.translate(24,0); p.scale(-1,1);}
            else {p.translate(0,24); p.scale(1,-1);}
        }
        for (int x : {6,9,10,14,18}) p.drawLine(x,8,x,16);
        break;
    case Mark::Help:
        p.drawEllipse(QRectF(2,2,20,20));
        p.drawArc(QRectF(9,7,6,6),0,175*16);
        p.drawLine(15,10,12,13); p.drawLine(12,13,12,14); p.drawPoint(12,17);
        break;
    case Mark::Reset:
        p.drawArc(QRectF(4,4,16,16),-205*16,335*16);
        p.drawLine(4,4,4,9); p.drawLine(4,9,9,9);
        break;
    case Mark::Lock:
        p.drawRoundedRect(QRectF(5,10,14,11),2,2);
        p.drawArc(QRectF(8,2,8,12),0,180*16);
        p.drawLine(8,8,8,10); p.drawLine(16,8,16,10); p.drawLine(12,14,12,17);
        break;
    case Mark::Arrow:
        p.drawLine(3,12,21,12); p.drawLine(15,6,21,12); p.drawLine(15,18,21,12);
        break;
    case Mark::Check:
        p.drawPolyline(QPolygonF{{3,12},{9,18},{21,6}});
        break;
    }
    p.end();
    img.setDevicePixelRatio(4);
    return img;
}

void glow(QPainter &p, QPointF c, double r, QColor color)
{
    QRadialGradient g(c,r);
    g.setColorAt(0,color);
    color.setAlpha(0);
    g.setColorAt(1,color);
    p.fillRect(QRectF(c.x()-r,c.y()-r,2*r,2*r),g);
}

void star(QPainter &p, double x, double y, double r)
{
    glow(p,{x,y},r*2.8,QColor(246,200,122,70));
    QPainterPath shape({x,y-r});
    shape.quadTo(x,y,x+.74*r,y);
    shape.quadTo(x,y,x,y+r);
    shape.quadTo(x,y,x-.74*r,y);
    shape.quadTo(x,y,x,y-r);
    p.fillPath(shape,QColor("#ffe7b4"));
}

// 以书脊为原点，沿每一页画贝塞尔曲线，左右两边镜像。
void pages(QPainter &p, int side)
{
    p.save();
    p.scale(side,1);
    for (int i=0;i<=42;++i) {
        const double t=i/42.;
        const double s=std::pow(t,3);
        const double lift=(side==1 ? 84:64)*s;
        const double edge=231-26*t-42*s;
        const double height=-32-31*t-lift;
        QPointF spine(0,7-10*t), corner(edge,height);
        QPainterPath front(spine);
        front.cubicTo(55-20*s,-42-87*s,132-30*s,-7-37*t-lift,edge,height);
        QPainterPath sheet=front;
        sheet.lineTo(corner-QPointF(35,58));
        sheet.cubicTo(90-24*s,height-40,51-13*s,-96-54*s,0,-57);
        sheet.closeSubpath();
        if (i==0 || i>33) {
            QLinearGradient paper(0,-40,edge,height);
            paper.setColorAt(0,QColor(210,164,101,58));
            paper.setColorAt(.38,QColor(135,99,63,20));
            paper.setColorAt(1,QColor(236,190,115,37));
            p.fillPath(sheet,paper);
            p.setPen(QPen(QColor(255,218,156,128),.75));
            p.drawPath(sheet);
        }
        p.setPen(QPen(QColor(255,222,165,i%4==0 ? 195:104),i==0 ? 1.8:.78));
        p.drawPath(front);
        p.setPen(QPen(QColor(252,212,144,80),.7));
        p.drawLine(corner,corner-QPointF(35,58));
        if (i==42) {
            for (int j=0;j<34;j++) {
                double v=j/34.;
                QPainterPath trace({0,spine.y()-54*v});
                trace.cubicTo(35+(side==1 ? 3:8)*v,-129-21*v,
                              102-36*v,height+16-56*v,edge-35*v,height-58*v);
                p.setPen(QPen(QColor(255,221,159,70),.5));
                p.drawPath(trace);
            }
        }
    }
    QPainterPath cover({0,15});
    cover.cubicTo(59,-34,152,0,242,-27);
    cover.lineTo(200,-93);
    p.setPen(QPen(QColor("#ebc78a"),1.7));
    p.drawPath(cover);
    p.restore();
}

QPixmap drawBook()
{
    QPixmap img(1800,1110);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(3,3);
    p.translate(300,190);
    glow(p,{0,0},183,QColor(171,130,77,35));
    p.setPen(QPen(QColor(224,184,123,66),.8));
    p.drawEllipse(QPointF(0,8),154,154);
    p.setPen(QPen(QColor(239,201,138,106),1,Qt::DotLine));
    p.drawEllipse(QPointF(0,8),167,167);
    p.save();
    p.rotate(-15);
    p.setPen(QPen(QColor(228,196,140,78),.8));
    p.drawEllipse(QPointF(0,16),274,89);
    p.restore();
    QRandomGenerator random(315);
    for (int i=0;i<1600;i++) {
        const double x=random.generateDouble()*546-273;
        const double y=random.generateDouble()*328-164;
        double intensity=1-std::hypot(x/281,y/184);
        if (intensity<0) continue;
        double r=.23+std::pow(random.generateDouble(),5)*1.12;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(254,217,152,int(250*std::sqrt(intensity))));
        p.drawEllipse(QPointF(x,y),r,r);
    }
    p.setBrush(Qt::NoBrush);
    p.translate(0,109);
    p.rotate(-4);
    pages(p,-1);
    pages(p,1);
    glow(p,{0,-12},70,QColor(255,206,119,76));
    glow(p,{0,-8},18,QColor(255,231,170,122));
    p.rotate(4); p.translate(0,-109);
    star(p,0,-146,13); star(p,128,-78,6); star(p,-161,-55,7);
    star(p,224,-63,9); star(p,-66,-86,5); star(p,57,-108,4);
    star(p,-217,-11,4); star(p,164,92,4); star(p,-94,130,5);
    return img;
}
}

QIcon lineIcon(Mark shape, QColor color)
{
    QIcon icon(glyph(shape,color));
    icon.addPixmap(glyph(shape,QColor("#edcf9b")),QIcon::Normal,QIcon::On);
    return icon;
}

BookArt::BookArt(QWidget *parent) : QWidget(parent), illustration(drawBook())
{
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
}

void BookArt::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QRect target(QPoint(),illustration.size().scaled(size(),Qt::KeepAspectRatio));
    target.moveCenter(rect().center());
    p.drawPixmap(target,illustration);
}
