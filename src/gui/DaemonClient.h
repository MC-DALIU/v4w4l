// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include <QJsonObject>
#include <QLocalSocket>
#include <QTimer>
#include <QQueue>
#include <functional>

namespace v4w::gui {
// Exactly one in-flight request. Replies are correlated by request_id; timed-out
// or disconnected sessions discard all edits and require a fresh successful get.
class DaemonClient : public QObject {
public:
    explicit DaemonClient(QObject *parent = nullptr);
    ~DaemonClient() override;
    void start(const QString &socketPath);
    bool synchronized() const { return synchronized_; }
    bool pending() const;
    void refresh();
    void reconnectNow();
    void patch(const QString &field, const QJsonValue &value);
    void command(QJsonObject request, std::function<void(bool, const QJsonObject &)> done = {});
    std::function<void(const QJsonObject &)> onState;
    std::function<void(bool)> onReady;
    std::function<void(const QString &)> onStatus;
    std::function<void(bool)> onPending;
    // code is the daemon's stable identifier ("ir_missing", "state_save_failed");
    // empty when the message only exists as text.
    std::function<void(const QString &text, const QString &code)> onWarning;
private:
    struct Request { QJsonObject object; std::function<void(bool,const QJsonObject &)> done; };
    void pump();
    void readReplies();
    void reset(const QString &reason);
    void deliverState(const QJsonObject &state);
    QLocalSocket socket_;
    QTimer reconnect_, poll_, timeout_, debounce_;
    QString path_;
    QByteArray buffer_;
    QQueue<Request> queue_;
    Request active_;
    QJsonObject unsent_, inFlightPatch_;
    bool synchronized_ = false, busy_ = false, confirming_ = false;
    quint64 nextId_ = 0;
    QString reconciliationError_;
};
}
