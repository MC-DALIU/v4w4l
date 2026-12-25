// SPDX-License-Identifier: GPL-3.0-only
#include "SingleInstance.h"
#include <QDir>
#include <QElapsedTimer>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QThread>
#include <unistd.h>

namespace v4w::gui {
SingleInstance::SingleInstance(QObject *parent) : QObject(parent) {
    connect(&server_, &QLocalServer::newConnection, this, &SingleInstance::handleConnection);
}

SingleInstance::~SingleInstance() {
    server_.close();
    if (lock_) lock_->unlock();
}

QString SingleInstance::defaultSocketPath() {
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty()) runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!runtime.isEmpty()) return runtime + "/v4w-gui.sock";
    return QDir::tempPath() + "/v4w-gui-" + QString::number(static_cast<unsigned>(::getuid())) + ".sock";
}

bool SingleInstance::acquireOrActivate(const QString &socketPath, bool activateWindow, int waitMs,
                                       bool debugConsole) {
    if (socketPath.isEmpty()) return true;
    QDir().mkpath(QFileInfo(socketPath).absolutePath());

    lock_ = std::make_unique<QLockFile>(socketPath + ".lock");
    lock_->setStaleLockTime(0);

    if (lock_->tryLock(0)) {
        QLocalServer::removeServer(socketPath);
        if (server_.listen(socketPath)) return true;
        // Listening failed for an unexpected reason; still allow the GUI to run
        // rather than leaving the user without a window.
        lock_->unlock();
        lock_.reset();
        return true;
    }

    // Another instance holds the lock. Wait briefly in case it is still binding
    // its local socket, then hand off and exit.
    QElapsedTimer elapsed;
    elapsed.start();
    do {
        QLocalSocket peer;
        peer.connectToServer(socketPath);
        if (peer.waitForConnected(100)) {
            const QByteArray command = debugConsole ? "debug\n"
                                      : (activateWindow ? "show\n" : "ping\n");
            peer.write(command);
            peer.flush();
            peer.waitForBytesWritten(150);
            peer.waitForReadyRead(200);
            peer.disconnectFromServer();
            return false;
        }
        QThread::msleep(25);
    } while (elapsed.elapsed() < waitMs);

    // The lock holder is unresponsive; fall back to launching rather than
    // silently doing nothing when the user clicked the app icon.
    lock_.reset();
    return true;
}

void SingleInstance::handleConnection() {
    while (auto *client = server_.nextPendingConnection()) {
        connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        if (!client->canReadLine()) client->waitForReadyRead(100);
        const QByteArray line = client->readLine().trimmed();
        client->write("ok\n");
        client->flush();
        client->disconnectFromServer();
        if (line == "show" && onActivateRequested) onActivateRequested();
        if (line == "debug") {
            if (onActivateRequested) onActivateRequested();
            if (onDebugRequested) onDebugRequested();
        }
    }
}
}
