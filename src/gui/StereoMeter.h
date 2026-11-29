// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "MeterBallistics.h"
#include <QWidget>
#include <array>
namespace v4w::gui {
// Compact horizontal stereo sample-peak meter, independent of Qt style padding.
class StereoMeter final : public QWidget {
public:
    explicit StereoMeter(const QString &title,QWidget *parent=nullptr);
    void observe(float left,float right);
    void setAvailable(bool available);
    // Safety ceiling shown as a vertical marker on the output meter.
    void setLimitDb(double db){limitDb_=db;update();}
    void setLimitEnabled(bool enabled){showLimit_=enabled;update();}
    double limitDb()const{return limitDb_;}
    void advance(double seconds);
    QSize minimumSizeHint()const override{return QSize(240,77);}
    QSize sizeHint()const override{return QSize(290,77);}
    double level(int channel)const{return levels_[channel].value();}
    double heldPeak(int channel)const{return held_[channel];}
protected:
    void paintEvent(QPaintEvent *)override;
    void mousePressEvent(QMouseEvent *)override;
private:
    QString title_;
    std::array<MeterBallistics,2> levels_;
    std::array<double,2> held_{{-60,-60}},holdSeconds_{{0,0}},overload_{{0,0}};
    std::array<float,2> pending_{{0,0}};
    bool available_=false;
    double limitDb_=-1.0;
    bool showLimit_=false;
};
}
