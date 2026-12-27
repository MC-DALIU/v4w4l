// SPDX-License-Identifier: GPL-3.0-only
#include "EqEditor.h"
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUndoCommand>
#include <QShortcut>
#include <algorithm>
#include <cmath>
namespace v4w::gui {
namespace {
double rawDb(float g) { return g<=0 ? -120. : std::max(-120.,20.*std::log10(double(g))); }
QString frequency(float f) { return f>=1000?QString::number(f/1000.,'g',3)+"k":QString::number(f,'g',3); }
class EditCommand : public QUndoCommand {
public:
    EditCommand(std::function<void(const eq::Gains &)> apply,eq::Gains before,eq::Gains after,QString label)
        : QUndoCommand(label),apply_(std::move(apply)),before_(before),after_(after) {}
    void undo() override { apply_(before_); }
    void redo() override { if(first_) first_=false; else apply_(after_); }
private: std::function<void(const eq::Gains &)> apply_; eq::Gains before_,after_; bool first_=true;
};
}
class EqPlot : public QWidget {
public:
    explicit EqPlot(EqEditor *editor):QWidget(editor),editor_(editor) {
        setObjectName("eqPlot"); setFocusPolicy(Qt::StrongFocus); setMinimumHeight(210);
        setAccessibleName("18 段 EQ：左右选频段，上下调节，Shift 精调，Home 归零");
    }
    QRectF plotRect() const { return QRectF(rect()).adjusted(48,20,-16,-30); }
    double x(double hz) const { auto r=plotRect(); return r.left()+std::log(hz/20.)/std::log(1000.)*r.width(); }
    double y(double db) const { auto r=plotRect(); return r.bottom()-(db-minimumDb_)/(maximumDb_-minimumDb_)*r.height(); }
    double db(double pos) const { auto r=plotRect(); return std::clamp(minimumDb_+(r.bottom()-pos)/r.height()*(maximumDb_-minimumDb_),-120.,13.); }
    int selected_=8; bool dragging_=false,enabled_=false,bypass_=false; double minimumDb_=-24,maximumDb_=18,sampleRate_=48000;
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        auto r=plotRect(); const auto text=palette().color(QPalette::Text),accent=palette().color(QPalette::Highlight);
        p.fillRect(r,palette().color(QPalette::Base));
        QColor grid=text; grid.setAlpha(35); p.setFont(QFont(font().family(),8));
        const double step=minimumDb_ < -60 ? 20 : 6;
        for(double d=std::ceil(minimumDb_/step)*step;d<=maximumDb_;d+=step) {
            p.setPen(QPen(grid,d==0?1.5:1)); p.drawLine(QPointF(r.left(),y(d)),QPointF(r.right(),y(d)));
            p.setPen(text); p.drawText(QRectF(0,y(d)-9,42,18),Qt::AlignRight|Qt::AlignVCenter,QString::number(d));
        }
        for(double f:{20.,100.,1000.,10000.,20000.}) {
            p.setPen(grid); p.drawLine(QPointF(x(f),r.top()),QPointF(x(f),r.bottom()));
            p.setPen(text); p.drawText(QRectF(x(f)-22,r.bottom()+6,44,18),Qt::AlignCenter,frequency(f));
        }
        p.save(); p.setClipRect(r);
        const auto coeff=eq::coefficients_from_linear_gains(editor_->gains_,sampleRate_,editor_->responseQ_);
        QPainterPath response;
        for(int i=0;i<=480;++i) {
            const double f=20*std::pow(1000.,i/480.);
            const QPointF point(x(f),y(eq::response_db(f,coeff,sampleRate_)));
            if(!i) response.moveTo(point); else response.lineTo(point);
        }
        QPainterPath fill=response;fill.lineTo(r.right(),r.bottom());fill.lineTo(r.left(),r.bottom());fill.closeSubpath();
        QLinearGradient gradient(r.topLeft(),r.bottomLeft());QColor top=accent,bottom=accent;top.setAlpha(205);bottom.setAlpha(0);gradient.setColorAt(0,top);gradient.setColorAt(1,bottom);p.fillPath(fill,gradient);
        p.setPen(QPen(accent,2)); p.drawPath(response);
        QPainterPath controls;
        for(int i=0;i<18;++i){QPointF point(x(eq::kCenterFrequenciesHz[i]),y(rawDb(editor_->gains_[i])));if(!i)controls.moveTo(point);else controls.lineTo(point);}
        QColor faint=accent;faint.setAlpha(80);p.setPen(QPen(faint,1,Qt::DashLine));p.drawPath(controls);
        // Anchor values are parameters, not interpolated frequency response.
        for(int i=0;i<int(eq::kBandCount);++i) {
            const double actual=rawDb(editor_->gains_[i]);
            const QPointF point(x(eq::kCenterFrequenciesHz[i]),std::clamp(y(actual),r.top()+4,r.bottom()-4));
            p.setPen(QPen(i==selected_?text:accent,1.5)); p.setBrush(i==selected_?accent:palette().color(QPalette::Base));
            p.drawEllipse(point,i==selected_?5:3.5,i==selected_?5:3.5);
            if(actual<minimumDb_) p.drawText(QRectF(point.x()-8,point.y()-16,16,14),Qt::AlignCenter,"↓");
        }
        p.restore(); p.setPen(text);
        p.drawText(QRectF(r.left(),0,r.width(),18),Qt::AlignRight,QString("当前引擎 EQ 理论响应 · 圆点：原始参数%1").arg(bypass_?" · 全局旁路，编辑预览":!enabled_?" · EQ 未启用，编辑预览":""));
    }
    int nearest(QPointF pos) const {
        if(!plotRect().adjusted(-8,-8,8,8).contains(pos))return -1;
        int best=-1; double distance=16;const auto r=plotRect();
        for(int i=0;i<18;++i) {
            const QPointF point(x(eq::kCenterFrequenciesHz[i]),std::clamp(y(rawDb(editor_->gains_[i])),r.top()+4,r.bottom()-4));
            if(double d=std::hypot(pos.x()-point.x(),pos.y()-point.y());d<distance){distance=d;best=i;}
        }
        return best;
    }
    void mousePressEvent(QMouseEvent *e) override {
        if(e->button()!=Qt::LeftButton || !plotRect().adjusted(-10,-10,10,10).contains(e->position())) return;
        const int band=nearest(e->position()); if(band<0) return;
        selected_=band; dragging_=true; before_=editor_->gains_; start_=e->position(); startDb_=rawDb(before_[band]);
        setFocus(); editor_->updateSelection(); update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(!dragging_) return;
        double delta=(start_.y()-e->position().y())/plotRect().height()*(maximumDb_-minimumDb_);
        if(e->modifiers()&Qt::ShiftModifier) delta*=.1;
        editor_->setBandDb(selected_,std::round(std::clamp(startDb_+delta,-120.,13.)*10)/10.);
    }
    void mouseReleaseEvent(QMouseEvent *) override { if(dragging_) { dragging_=false; editor_->commit(before_,"拖动 EQ 频段"); } }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        const int band=nearest(e->position()); if(band<0)return;
        auto before=editor_->gains_; selected_=band; editor_->setBandDb(band,0); editor_->commit(before,"频段归零");
    }
    void keyPressEvent(QKeyEvent *e) override {
        if(e->key()==Qt::Key_Left || e->key()==Qt::Key_Right) {
            selected_=std::clamp(selected_+(e->key()==Qt::Key_Left?-1:1),0,17); editor_->updateSelection(); update(); return;
        }
        if(e->key()==Qt::Key_Up || e->key()==Qt::Key_Down || e->key()==Qt::Key_Home) {
            auto before=editor_->gains_; const double step=e->modifiers()&Qt::ShiftModifier?.1:1.;
            editor_->setBandDb(selected_,e->key()==Qt::Key_Home?0:rawDb(before[selected_])+(e->key()==Qt::Key_Up?step:-step));
            editor_->commit(before,"键盘 EQ 调节"); return;
        }
        QWidget::keyPressEvent(e);
    }
private: EqEditor *editor_; eq::Gains before_{}; QPointF start_; double startDb_=0;
};
EqEditor::EqEditor(QWidget *parent):QWidget(parent) {
    gains_.fill(1);comparisonA_=comparisonB_=gains_;auto *v=new QVBoxLayout(this); v->setContentsMargins(0,0,0,0);
    auto *tools=new QHBoxLayout; auto *undoButton=new QPushButton("撤销"), *redoButton=new QPushButton("重做"),*reset=new QPushButton("全部归零");
    auto *range=new QComboBox; range->addItems({"−24…+18 dB","−120…+20 dB"});range->setToolTip("等比例 dB 显示范围");
    auto *saveA=new QPushButton("存对比点"),*a=new QPushButton("EQ A"),*b=new QPushButton("EQ B");
    a->setObjectName("compareA");b->setObjectName("compareB");
    saveA->setToolTip("只在本次会话保存当前 18 段 EQ 为 A；后续编辑为 B。不开关 EQ，不改变其他效果。");
    tools->addWidget(undoButton);tools->addWidget(redoButton);tools->addWidget(reset);tools->addWidget(saveA);tools->addWidget(a);tools->addWidget(b);tools->addStretch();tools->addWidget(range);
    connect(saveA,&QPushButton::clicked,this,[this]{saveComparisonPoint();});connect(a,&QPushButton::clicked,this,[this]{compareA();});connect(b,&QPushButton::clicked,this,[this]{compareB();});
    v->addLayout(tools); plot_=new EqPlot(this); v->addWidget(plot_);
    auto *row=new QHBoxLayout; band_=new QComboBox; band_->setObjectName("eqBand");
    for(float f:eq::kCenterFrequenciesHz) band_->addItem(frequency(f)+" Hz");
    value_=new QDoubleSpinBox; value_->setObjectName("eqBandGain"); value_->setRange(-120,13); value_->setDecimals(1); value_->setSingleStep(.1); value_->setSuffix(" dB"); value_->setKeyboardTracking(false);
    row->addWidget(new QLabel("所选频段")); row->addWidget(band_); row->addWidget(value_); row->addStretch(); v->addLayout(row);
    hint_=new QLabel; hint_->setWordWrap(true); hint_->setMinimumHeight(20); v->addWidget(hint_);
    plot_->setToolTip("拖动圆点 · Shift 精调 · ← → 选频段 · ↑ ↓ 调节 · Home 归零 · Ctrl+Z / Ctrl+Shift+Z。实线为理论响应，虚线连接原始控制点。");
    connect(range,&QComboBox::currentIndexChanged,this,[this](int i){ plot_->minimumDb_=i?-120:-24; plot_->maximumDb_=i?20:18; plot_->update(); });
    connect(band_,&QComboBox::currentIndexChanged,this,[this](int i){ plot_->selected_=i; updateSelection(); plot_->update(); });
    connect(value_,&QDoubleSpinBox::valueChanged,this,[this](double db){ auto before=gains_; setBandDb(plot_->selected_,db); commit(before,"输入 EQ 增益"); });
    connect(undoButton,&QPushButton::clicked,this,[this]{undo();}); connect(redoButton,&QPushButton::clicked,this,[this]{redo();});
    connect(reset,&QPushButton::clicked,this,[this]{ eq::Gains g;g.fill(1);applyUserGains(g,"全部归零"); });
    auto *undoKey=new QShortcut(QKeySequence::Undo,this); undoKey->setContext(Qt::WidgetWithChildrenShortcut); connect(undoKey,&QShortcut::activated,this,[this]{undo();});
    auto *redoKey=new QShortcut(QKeySequence::Redo,this); redoKey->setContext(Qt::WidgetWithChildrenShortcut); connect(redoKey,&QShortcut::activated,this,[this]{redo();});
    connect(&history_,&QUndoStack::canUndoChanged,undoButton,&QPushButton::setEnabled); connect(&history_,&QUndoStack::canRedoChanged,redoButton,&QPushButton::setEnabled);
    undoButton->setEnabled(false); redoButton->setEnabled(false); updateSelection();
}
void EqEditor::setGains(const eq::Gains &g) { if(!comparisonInitialized_){comparisonA_=comparisonB_=g;comparisonInitialized_=true;}if(g==gains_) return; gains_=g;if(!comparingA_)comparisonB_=g;history_.clear();updateSelection();plot_->update(); }
void EqEditor::saveComparisonPoint(){comparisonA_=comparisonB_=gains_;comparisonInitialized_=true;comparingA_=false;}
void EqEditor::compareA(){if(!comparingA_)comparisonB_=gains_;comparingA_=true;applyUserGains(comparisonA_,"EQ 对比 A");}
void EqEditor::compareB(){comparingA_=false;applyUserGains(comparisonB_,"EQ 对比 B");}
void EqEditor::restore(const eq::Gains &g) { gains_=g;updateSelection();plot_->update();if(onChanged)onChanged(gains_); }
void EqEditor::applyUserGains(const eq::Gains &g,const QString &label) { auto before=gains_;restore(g);commit(before,label); }
void EqEditor::commit(const eq::Gains &before,const QString &label) { if(before!=gains_)history_.push(new EditCommand([this](const eq::Gains &g){restore(g);},before,gains_,label)); }
void EqEditor::setBandDb(int band,double db) { comparingA_=false;gains_[band]=float(eq::linear_gain_from_db(std::clamp(db,-120.,13.)));updateSelection();plot_->update();if(onChanged)onChanged(gains_); }
void EqEditor::updateSelection() {
    QSignalBlocker a(band_),b(value_); band_->setCurrentIndex(plot_->selected_); const float raw=gains_[plot_->selected_];value_->setValue(rawDb(raw));
    hint_->setText(raw<=1.000001e-6f?QString("原始线性值 %1（≤ −120 dB）；DSP 单段有效夹限 −60 dB，原值保留。").arg(double(raw),0,'g',6):rawDb(raw)<-60?QString("原始 %1 dB；DSP 单段有效夹限 −60 dB。原始参数仍保留。").arg(rawDb(raw),0,'f',1):rawDb(raw)>13?QString("原始 %1 dB；DSP 单段有效上限 +13 dB。原始参数仍保留，编辑后使用允许范围。").arg(rawDb(raw),0,'f',1):"DSP 单段有效范围 −60…+13 dB；低于 −60 dB 的原始参数可保留，理论响应采用实际夹限。");
}
void EqEditor::setActive(bool enabled,bool bypass){plot_->enabled_=enabled;plot_->bypass_=bypass;plot_->update();}
void EqEditor::setSampleRate(double rate) { if(rate>0){plot_->sampleRate_=rate;plot_->update();} }

void EqEditor::setResponseQ(double q) {
    if (!(q > 0.0) || q == responseQ_) return;
    responseQ_ = q;
    if (plot_) plot_->update();
}
void EqEditor::undo(){history_.undo();} void EqEditor::redo(){history_.redo();}
bool EqEditor::editing()const{return plot_->dragging_||value_->hasFocus()||value_->isAncestorOf(QApplication::focusWidget());}
int EqEditor::selectedBand()const{return plot_->selected_;}
}
