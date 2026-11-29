// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QWidget>
#include <QDoubleSpinBox>
#include <QSlider>
#include <functional>
namespace v4w::gui {
// Guard every value-changing control, but propagate ordinary wheel input to
// the enclosing scroll area instead of consuming it (Ctrl opts into editing).
class WheelGuard : public QObject {
public: using QObject::QObject;
protected: bool eventFilter(QObject *object, QEvent *event) override;
};
class ParameterControl : public QWidget {
public:
    ParameterControl(double minimum, double maximum, double step, double defaultValue,
                     const QString &unit, QWidget *parent = nullptr);
    void setValue(double value);
    double value() const;
    bool editing() const;
    std::function<void(double)> onChanged;
private:
    QSlider *slider_;
    QDoubleSpinBox *spin_;
    double minimum_, step_;
};
}
