// SPDX-License-Identifier: GPL-3.0-only
#include "StereoMeter.h"
#include <QPainter>
#include <QMouseEvent>
#include <algorithm>
#include <cmath>
namespace v4w::gui {
StereoMeter::StereoMeter(const QString &title,QWidget *parent):QWidget(parent),title_(title){
    setMinimumSize(minimumSizeHint());setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    setAccessibleName(title+"左右声道电平");
    setToolTip("采样峰值，非true-peak。绿色 < −18、黄色 −18…−6、红色 > −6 dBFS；白线保持峰值1秒后回落。过载指示保持2秒，点击清除。");
}
void StereoMeter::observe(float left,float right){
    setAvailable(true);const float values[]{left,right};
    for(int c=0;c<2;++c)if(std::isfinite(values[c])&&values[c]>=0){levels_[c].observe(values[c]);pending_[c]=std::max(pending_[c],values[c]);}
}
void StereoMeter::setAvailable(bool value){if(available_==value)return;available_=value;if(!value)for(auto &level:levels_)level.reset();update();}
void StereoMeter::advance(double seconds){
    seconds=std::clamp(seconds,0.0,.25);bool changed=false;
    for(int c=0;c<2;++c){const double before=levels_[c].value(),oldHeld=held_[c],oldOver=overload_[c];levels_[c].advance(seconds);
        const double peak=pending_[c]>0?20*std::log10(double(pending_[c])):-60;
        if(peak>=held_[c]){held_[c]=peak;holdSeconds_[c]=1.0;}
        else if(holdSeconds_[c]>0)holdSeconds_[c]=std::max(0.0,holdSeconds_[c]-seconds);
        else held_[c]=std::max(-60.0,held_[c]-12*seconds);
        if(pending_[c]>=1.0f)overload_[c]=2;else overload_[c]=std::max(0.0,overload_[c]-seconds);
        pending_[c]=0;changed|=std::abs(before-levels_[c].value())>.02||std::abs(oldHeld-held_[c])>.02||((oldOver>0)!=(overload_[c]>0));
    }
    if(changed&&isVisible())update();
}
void StereoMeter::mousePressEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton){overload_.fill(0);held_.fill(-60);holdSeconds_.fill(0);update();}}
void StereoMeter::paintEvent(QPaintEvent *){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing,false);
    QFont font=this->font();font.setPointSizeF(std::max(8.0,font.pointSizeF()-1));p.setFont(font);
    const auto text=palette().color(QPalette::WindowText);const auto background=palette().color(QPalette::Base);
    const int left=18,right=width()-13;const double span=std::max(1,right-left);
    auto x=[&](double db){return left+span*std::clamp((db+60.)/60.,0.,1.);};
    const double maxPeak=std::max(held_[0],held_[1]);
    const QString reading=!available_?QString("—"):maxPeak<=-60?QString("≤ −60 dBFS"):QString::number(maxPeak,'f',1)+" dBFS";
    const QString heading=showLimit_?title_+QString(" · 上限 %1").arg(limitDb_,0,'f',1):title_;
    p.setPen(text);p.drawText(QRect(0,0,width(),18),Qt::AlignLeft|Qt::AlignVCenter,heading);
    p.drawText(QRect(0,0,width()-1,18),Qt::AlignRight|Qt::AlignVCenter,reading);
    for(int c=0;c<2;++c){const int y=22+c*17;QRectF bar(left,y,span,11);
        p.setPen(text);p.drawText(QRect(0,y-2,14,15),Qt::AlignLeft|Qt::AlignVCenter,c==0?"L":"R");p.fillRect(bar,background);
        if(available_){const double end=x(levels_[c].value());
            for(const auto &segment:std::array<std::pair<double,QColor>,3>{{{-18,QColor(42,180,110)},{-6,QColor(226,186,48)},{0,QColor(224,71,65)}}}){
                const double start=segment.first==-18?left:segment.first==-6?x(-18):x(-6);const double finish=std::min(end,x(segment.first));
                if(finish>start)p.fillRect(QRectF(start,y,finish-start,11),segment.second);
            }
            if(held_[c]>-60){p.setPen(text);const int mark=int(std::lround(x(held_[c])));p.drawLine(mark,y,mark,y+10);}
        }else{p.setPen(palette().color(QPalette::Disabled,QPalette::Text));p.drawText(bar,Qt::AlignCenter,"—");}
        p.fillRect(QRect(right+4,y,6,11),overload_[c]>0?QColor(240,55,55):palette().color(QPalette::Mid));
    }
    // Safety-limit marker: dashed vertical line across both bars.
    if(showLimit_){
        const int limitX=int(std::lround(x(limitDb_)));
        QPen limitPen(palette().color(QPalette::Highlight));
        limitPen.setStyle(Qt::DashLine);limitPen.setWidth(2);
        p.setPen(limitPen);p.drawLine(limitX,20,limitX,50);
    }
    p.setPen(text);
    for(int db:{-60,-48,-36,-24,-18,-12,-6,0}){
        if(width()<280&&(db==-48||db==-24||db==-12))continue;const int px=int(std::lround(x(db)));p.drawLine(px,52,px,55);
        const QString label=QString::number(db);const int half=p.fontMetrics().horizontalAdvance(label)/2;
        p.drawText(QRect(px-half-2,56,2*half+4,16),Qt::AlignHCenter|Qt::AlignTop,label);}
}
}
