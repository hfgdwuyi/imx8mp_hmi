#pragma once
#include <QPainter>
#include <QFont>
#include <QFontMetrics>
#include <QColor>
#include <QPen>
#include <QBrush>
#include <QRectF>
#include <QLinearGradient>
#include <string>
#include <ctime>

#define C(r,g,b) QColor(r,g,b)
static const QColor BG=C(6,11,19), BG2=C(10,19,31), HEADER=C(9,17,29);
static const QColor PANEL=C(12,23,37), PANEL2=C(15,30,46);
static const QColor BORDER=C(27,50,72), BORDER2=C(38,66,90);
static const QColor TEAL=C(38,201,178), TEAL_D=C(20,96,90);
static const QColor TEXT=C(231,240,248), DIM=C(126,150,172), MUTED=C(80,102,124);
static const QColor OK=C(56,210,130), WARN=C(255,176,32), DANGER=C(255,92,108);
static const QColor WHITE=C(255,255,255);

static inline std::string fmtTime(){char b[32];time_t t=time(nullptr);struct tm m;localtime_r(&t,&m);strftime(b,sizeof(b),"%H:%M:%S",&m);return b;}
static inline std::string fmtDate(){static const char* wd[]={"周日","周一","周二","周三","周四","周五","周六"};char b[64];time_t t=time(nullptr);struct tm m;localtime_r(&t,&m);strftime(b,sizeof(b),"%Y-%m-%d",&m);return std::string(b)+" "+wd[m.tm_wday];}

// Thin adapter over QPainter. Page code uses device pixels (1920x1080).
struct Painter {
    QPainter& q; const QString& family; const QImage& phantom;
    Painter(QPainter& q_,const QString& f,const QImage& img):q(q_),family(f),phantom(img){}
    void fillRect(int x0,int y0,int x1,int y1,const QColor& c){q.fillRect(QRect(x0,y0,x1-x0,y1-y0),c);}
    void fillCircle(int cx,int cy,int r,const QColor& c){q.setPen(Qt::NoPen);q.setBrush(c);q.drawEllipse(QPointF(cx,cy),r,r);}
    void strokeCircle(int cx,int cy,int r,const QColor& c,int w=1){q.setPen(QPen(c,w));q.setBrush(Qt::NoBrush);q.drawEllipse(QPointF(cx,cy),r,r);}
    void fillRRect(int x0,int y0,int x1,int y1,int r,const QColor& c){q.setPen(Qt::NoPen);q.setBrush(c);q.drawRoundedRect(QRectF(x0,y0,x1-x0,y1-y0),r,r);}
    void strokeRRect(int x0,int y0,int x1,int y1,int r,const QColor& oc,int w,const QColor& bg){q.setPen(QPen(oc,w));q.setBrush(bg);q.drawRoundedRect(QRectF(x0+w/2.0,y0+w/2.0,x1-x0-w,y1-y0-w),r,r);}
    void line(int x0,int y0,int x1,int y1,const QColor& c,int w=1){q.setPen(QPen(c,w,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));q.drawLine(QPointF(x0,y0),QPointF(x1,y1));}
    void text(int x,int y,const std::string& s,int px,const QColor& c,char ha='l',char va='a',bool bold=false){
        QFont f(family); f.setPixelSize(px); f.setBold(bold);
        q.setFont(f); q.setPen(c);
        QString str=QString::fromUtf8(s.c_str());
        QFontMetrics fm(f); int w=fm.horizontalAdvance(str); int asc=fm.ascent(),desc=fm.descent();
        int top=y; if(va=='m') top=y-(asc+desc)/2; else if(va=='b') top=y-(asc+desc);
        int xx=x; if(ha=='m') xx=x-w/2; else if(ha=='r') xx=x-w;
        q.drawText(xx,top+asc,str);
    }
    void image(int x,int y,int w,int h){q.drawImage(QRect(x,y,w,h),phantom);}
};

static inline void background(QPainter& q){QLinearGradient g(0,0,0,1080);g.setColorAt(0,BG);g.setColorAt(1,BG2);q.fillRect(QRect(0,0,1920,1080),g);}
