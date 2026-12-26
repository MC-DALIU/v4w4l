// SPDX-License-Identifier: GPL-3.0-only
#include "ParameterControl.h"
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QWheelEvent>
#include <QAbstractScrollArea>
#include <cmath>
namespace v4w::gui {
bool WheelGuard::eventFilter(QObject *object, QEvent *event) {
    if (event->type() == QEvent::Wheel &&
        (qobject_cast<QSlider *>(object) || qobject_cast<QAbstractSpinBox *>(object) || qobject_cast<QComboBox *>(object))) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (!(wheel->modifiers() & Qt::ControlModifier)) {
            auto *widget = qobject_cast<QWidget *>(object);
            for (auto *p = widget ? widget->parentWidget() : nullptr; p; p = p->parentWidget()) {
                if (auto *area = qobject_cast<QAbstractScrollArea *>(p)) {
                    const auto point = area->viewport()->mapFromGlobal(wheel->globalPosition().toPoint());
                    QWheelEvent forwarded(point, wheel->globalPosition(), wheel->pixelDelta(), wheel->angleDelta(),
                                          wheel->buttons(), wheel->modifiers(), wheel->phase(), wheel->inverted());
                    QApplication::sendEvent(area->viewport(), &forwarded);
                    return true;
                }
            }
            wheel->ignore(); return true;
        }
    }
    return QObject::eventFilter(object, event);
}
ParameterControl::ParameterControl(double lo, double hi, double step, double def, const QString &unit, QWidget *parent)
    : QWidget(parent), minimum_(lo), step_(step) {
    auto *row = new QHBoxLayout(this); row->setContentsMargins(0, 0, 0, 0); row->setSpacing(8);
    slider_ = new QSlider(Qt::Horizontal); slider_->setRange(0, int(std::lround((hi-lo)/step)));
    slider_->setMinimumWidth(100); slider_->setFocusPolicy(Qt::StrongFocus);
    spin_ = new QDoubleSpinBox; spin_->setRange(lo,hi); spin_->setSingleStep(step);
    // Derive displayed decimals from the step so debug-style steps such as
    // 0.0001 or 0.001 keep full precision (ordinary UI steps are unchanged:
    // 1 -> 0, 0.1 -> 1, 0.01 -> 2 decimals).
    int decimals = 0;
    double scaled = step;
    while (decimals < 6 && std::abs(scaled - std::round(scaled)) > 1e-9) {
        scaled *= 10.0;
        ++decimals;
    }
    spin_->setDecimals(decimals); spin_->setSuffix(unit); spin_->setKeyboardTracking(false);
    spin_->setMinimumWidth(102); spin_->setAlignment(Qt::AlignRight);
    auto *reset = new QPushButton("↺"); reset->setFixedWidth(30); reset->setToolTip(QString("重置为 %1%2").arg(def).arg(unit));
    row->addWidget(slider_,1); row->addWidget(spin_); row->addWidget(reset);
    setToolTip("直接输入精确数值；Ctrl + 滚轮调节，普通滚轮滚动页面");
    connect(slider_, &QSlider::valueChanged, this, [this](int v) {
        const QSignalBlocker block(spin_); spin_->setValue(minimum_ + v * step_);
        if (onChanged) onChanged(spin_->value());
    });
    connect(spin_, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        const QSignalBlocker block(slider_); slider_->setValue(int(std::lround((v-minimum_)/step_)));
        if (onChanged) onChanged(v);
    });
    connect(reset, &QPushButton::clicked, this, [this,def] { spin_->setValue(def); });
    setValue(def);
}
void ParameterControl::setValue(double v) {
    QSignalBlocker a(slider_), b(spin_); spin_->setValue(v); slider_->setValue(int(std::lround((v-minimum_)/step_)));
}
double ParameterControl::value() const { return spin_->value(); }
bool ParameterControl::editing() const { return slider_->isSliderDown() || spin_->hasFocus() || spin_->isAncestorOf(QApplication::focusWidget()); }
}
