// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>
#include <functional>
#include <memory>

namespace v4w::gui {
// Ensures only one v4w-gui process owns the control-panel tray icon per user
// session. Secondary launches forward "show" (unless started with --tray) and
// exit cleanly.
class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(QObject *parent = nullptr);
    ~SingleInstance() override;

    static QString defaultSocketPath();

    // Returns true if this process became the primary instance and is now
    // listening. Returns false if an existing instance accepted the handoff.
    bool acquireOrActivate(const QString &socketPath, bool activateWindow, int waitMs = 600,
                           bool debugConsole = false);

    std::function<void()> onActivateRequested;
    std::function<void()> onDebugRequested;

private:
    void handleConnection();

    std::unique_ptr<QLockFile> lock_;
    QLocalServer server_;
};
}
