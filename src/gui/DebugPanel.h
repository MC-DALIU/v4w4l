// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors
#pragma once
#include <QWidget>
#include <functional>
#include <QHash>
#include <QJsonObject>
#include <QStringList>

class QLabel;
class QPlainTextEdit;

namespace v4w::gui {
class DaemonClient;
class ParameterControl;

// Advanced page embedded panel: exposes the internal DSP tuning constants
// (v4w::kDebugSpecs) and a raw JSON patch box. These values are part of the
// current effect preset and are saved/loaded with JSON presets (VPF export
// keeps its fixed compatibility format and cannot carry them).
class DebugPanel : public QWidget {
    Q_OBJECT
public:
    explicit DebugPanel(DaemonClient *client, QWidget *parent = nullptr);
    // Called whenever the main window receives a full daemon state.
    void applyState(const QJsonObject &state);
    QJsonObject currentDebug() const;
    std::function<void()> onEdited;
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
