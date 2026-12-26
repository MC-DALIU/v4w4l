// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors
#pragma once
#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <QStringList>

class QLabel;
class QPlainTextEdit;

namespace v4w::gui {
class DaemonClient;
class ParameterControl;

// Debug console: exposes the internal DSP tuning constants (v4w::kDebugSpecs)
// and a raw JSON patch box. Opened by `v4w-gui --debug` or by clicking the
// version label on the About page seven times. Values are app-level state:
// they persist in state.json but never enter effects presets.
//
// Every field uses the shared ParameterControl (slider + editable spin box +
// reset button). The slider gives a usable coarse range while the spin box
// keeps exact values and keyboard entry; daemon state pushes never overwrite a
// control that is currently being edited.
class DebugDialog : public QDialog {
    Q_OBJECT
public:
    explicit DebugDialog(DaemonClient *client, QWidget *parent = nullptr);
    // Called whenever the main window receives a full daemon state.
    void applyState(const QJsonObject &state);
    QJsonObject currentDebug() const;
private:
    void sendCurrent();
    void fillJsonFromSpins();
    void applyJsonFromText();
    void resetAll();
    void resetGroup(const QString &group);

    DaemonClient *client_ = nullptr;
    QHash<QString, ParameterControl *> controls_;
    QStringList groups_;
    QLabel *status_ = nullptr;
    QPlainTextEdit *raw_ = nullptr;
    bool updating_ = false;
};
}
