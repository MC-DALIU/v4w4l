// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include <QLocalSocket>
#include <QTimer>
#include <QElapsedTimer>
#include <QJsonObject>
#include <functional>

namespace v4w::gui {
// Independent low-priority telemetry: one in-flight request, never a backlog.
class MeterClient final : public QObject {
public:
    explicit MeterClient(QObject *parent=nullptr);
    ~MeterClient() override;
    void start(const QString &path);
    void setActive(bool active);
    std::function<void(float,float)> onPeaks;
    std::function<void(float,float,float,float)> onStereoPeaks;
    std::function<void()> onUnavailable;
private:
    void tick();
    void readReplies();
    QLocalSocket socket_;
    QTimer timer_;
    QElapsedTimer outstandingAge_,reconnectAge_;
    QString path_,requestId_;
    QByteArray buffer_;
    quint64 nextId_=0;
    bool active_=false,pending_=false,unsupported_=false;
};
}
