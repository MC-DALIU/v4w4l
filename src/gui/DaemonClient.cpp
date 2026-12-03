// SPDX-License-Identifier: GPL-3.0-only
#include "DaemonClient.h"
#include <QJsonDocument>
#include <QSignalBlocker>

namespace v4w::gui {
DaemonClient::DaemonClient(QObject *parent) : QObject(parent) {
    timeout_.setSingleShot(true); timeout_.setInterval(4000);
    debounce_.setSingleShot(true); debounce_.setInterval(65);
    reconnect_.setInterval(1800); poll_.setInterval(1000);
    connect(&socket_, &QLocalSocket::connected, this, [this] {
        buffer_.clear(); if (onStatus) onStatus("控制连接已建立，正在同步…"); refresh();
    });
    connect(&socket_, &QLocalSocket::readyRead, this, [this] { readReplies(); });
    connect(&socket_, &QLocalSocket::disconnected, this, [this] { reset("控制连接已断开；未确认编辑已丢弃"); });
    connect(&socket_, &QLocalSocket::errorOccurred, this, [this](auto) {
        if (socket_.state() == QLocalSocket::UnconnectedState) reset("等待 v4wd 控制连接");
    });
    connect(&reconnect_, &QTimer::timeout, this, [this] {
        if (socket_.state() == QLocalSocket::UnconnectedState) socket_.connectToServer(path_);
    });
    connect(&poll_, &QTimer::timeout, this, [this] { if (synchronized_ && !pending() && !busy_) refresh(); });
    connect(&timeout_, &QTimer::timeout, this, [this] { reset("请求超时；编辑已停用，等待重新同步"); socket_.abort(); });
    connect(&debounce_, &QTimer::timeout, this, [this] { pump(); });
}
DaemonClient::~DaemonClient() {
    // socket_ is destroyed after callback/state members: sever its signals first.
    onState = {}; onReady = {}; onStatus = {}; onPending = {}; onWarning = {};
    disconnect(&socket_, nullptr, this, nullptr);
    socket_.abort();
}
void DaemonClient::start(const QString &path) {
    path_ = path; reconnect_.start(); poll_.start(); socket_.connectToServer(path_);
}
void DaemonClient::reconnectNow() {
    if (path_.isEmpty()) return;
    // Start a fresh socket so the next successful get belongs to the new daemon.
    {
        const QSignalBlocker block(&socket_);
        socket_.abort();
    }
    reset("正在重新读取后端状态…");
    socket_.connectToServer(path_);
}
bool DaemonClient::pending() const {
    return !unsent_.isEmpty() || !inFlightPatch_.isEmpty() || confirming_ || !queue_.isEmpty() ||
           (busy_ && active_.object.value("cmd").toString() != "get");
}
void DaemonClient::patch(const QString &field, const QJsonValue &value) {
    if (!synchronized_) return;
    unsent_.insert(field, value); debounce_.start();
    if (onPending) onPending(true);
}
void DaemonClient::command(QJsonObject o, std::function<void(bool,const QJsonObject &)> done) {
    if (!synchronized_) { if (done) done(false, {{"error", "尚未同步"}}); return; }
    queue_.enqueue({o, std::move(done)}); pump();
}
void DaemonClient::refresh() {
    if (socket_.state() != QLocalSocket::ConnectedState || busy_) return;
    // A queued write always precedes the next poll.
    if (!unsent_.isEmpty() || !queue_.isEmpty()) { pump(); return; }
    queue_.enqueue({{{"cmd", "get"}}, {}}); pump();
}
void DaemonClient::pump() {
    if (busy_ || socket_.state() != QLocalSocket::ConnectedState) return;
    if (confirming_) {
        active_ = {{{"cmd", "get"}}, {}};
    } else if (!unsent_.isEmpty()) {
        if (debounce_.isActive()) return;
        inFlightPatch_ = unsent_; unsent_ = {};
        auto o = inFlightPatch_; o.insert("cmd", "set"); active_ = {o, {}};
    } else if (!queue_.isEmpty()) active_ = queue_.dequeue();
    else { if (onPending) onPending(false); return; }
    active_.object.insert("request_id", QString::number(++nextId_));
    busy_ = true; timeout_.start();
    socket_.write(QJsonDocument(active_.object).toJson(QJsonDocument::Compact) + '\n');
}
void DaemonClient::deliverState(const QJsonObject &state) {
    QJsonObject display = state;
    // Polls/confirmations must not replace newer local edits still being sent.
    for (auto it = unsent_.begin(); it != unsent_.end(); ++it) display.insert(it.key(), it.value());
    for (const auto &queued : queue_) {
        if (queued.object.value("cmd") == "set_quantum") display.insert("quantum", queued.object.value("quantum"));
    }
    if (onState) onState(display);
}
void DaemonClient::readReplies() {
    buffer_ += socket_.readAll();
    if (buffer_.size() > 1024 * 1024) { reset("控制响应过大"); socket_.abort(); return; }
    while (buffer_.contains('\n')) {
        const int n = buffer_.indexOf('\n'); const auto line = buffer_.left(n); buffer_.remove(0, n + 1);
        QJsonParseError error; auto doc = QJsonDocument::fromJson(line, &error);
        if (error.error != QJsonParseError::NoError || !doc.isObject()) continue;
        auto reply = doc.object();
        if (!busy_ || reply.value("request_id") != active_.object.value("request_id")) continue;
        timeout_.stop(); busy_ = false;
        const auto cmd = active_.object.value("cmd").toString();
        const bool ok = reply.value("ok").toBool();
        auto callback = std::move(active_.done);
        if (!ok) {
            reconciliationError_ = "失败：" + reply.value("error").toString("daemon 拒绝请求");
            if (onStatus) onStatus(reconciliationError_);
            if (cmd == "get") {
                // A failed authoritative sync invalidates the edit session.
                reset(reconciliationError_); socket_.abort();
                if (callback) callback(false, reply);
                return;
            }
            inFlightPatch_ = {};
            // Reconcile rejected optimistic edits with authoritative state.
            confirming_ = cmd != "get";
        } else if (cmd == "get") {
            confirming_ = false; inFlightPatch_ = {};
            if (!reply.contains("eq_gains") || !reply.contains("pre")) {
                reset("状态不完整；编辑保持停用"); socket_.abort(); return;
            }
            synchronized_ = true; deliverState(reply); if (onReady) onReady(true);
            if (!reconciliationError_.isEmpty()) {
                if (onStatus) onStatus(reconciliationError_ + "；已重新读取实际状态");
                reconciliationError_.clear();
            }
        } else if (cmd == "set" || cmd == "set_quantum" || cmd == "load_json" || cmd == "load_preset" || cmd == "load_ir" || cmd == "reset") {
            confirming_ = true;
            if (onStatus) onStatus("daemon 已确认，正在读取实际状态…");
        }
        const QString warningCode=reply.value("warning_code").toString();
        if (!ok && onWarning) onWarning(reply.value("error").toString("daemon 拒绝请求"),warningCode);
        if (ok && reply.contains("warning") && onWarning)
            onWarning(reply.value("warning").toString(),warningCode);
        if (callback) callback(ok, reply);
        if (onPending) onPending(pending());
        pump();
    }
}
void DaemonClient::reset(const QString &reason) {
    timeout_.stop(); debounce_.stop(); synchronized_ = false; busy_ = false; confirming_ = false;
    unsent_ = {}; inFlightPatch_ = {}; buffer_.clear();
    auto old = std::move(queue_); queue_.clear();
    auto callback = std::move(active_.done); active_ = {};
    if (onReady) onReady(false);
    if (onPending) onPending(false);
    if (onStatus) onStatus(reason);
    if (callback) callback(false, {{"error", reason}});
    while (!old.isEmpty()) { auto r = old.dequeue(); if (r.done) r.done(false, {{"error", reason}}); }
}
}
