// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../core/EqResponse.h"
#include <QWidget>
#include <QUndoStack>
#include <functional>
class QComboBox;
class QDoubleSpinBox;
class QLabel;
namespace v4w::gui {
class EqPlot;
class EqEditor : public QWidget {
public:
    explicit EqEditor(QWidget *parent = nullptr);
    const eq::Gains &gains() const { return gains_; }
    void setGains(const eq::Gains &gains);
    void applyUserGains(const eq::Gains &gains, const QString &label = "EQ 预设");
    void setSampleRate(double sampleRate);
    // Match the drawn response to the daemon debug parameter eq_q.
    void setResponseQ(double q);
    void setActive(bool enabled, bool bypass);
    void saveComparisonPoint();
    void compareA();
    void compareB();
    void undo(); void redo();
    bool editing() const;
    int selectedBand() const;
    std::function<void(const eq::Gains &)> onChanged;
private:
    friend class EqPlot;
    void updateSelection();
    void setBandDb(int band, double db);
    void restore(const eq::Gains &gains);
    void commit(const eq::Gains &before, const QString &label);
    eq::Gains gains_{},comparisonA_{},comparisonB_{};
    bool comparisonInitialized_=false,comparingA_=false;
    double responseQ_=eq::kDefaultQ;
    QUndoStack history_;
    EqPlot *plot_;
    QComboBox *band_;
    QDoubleSpinBox *value_;
    QLabel *hint_;
};
}
