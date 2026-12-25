// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors
#include "DebugDialog.h"
#include "DaemonClient.h"
#include "core/DebugParams.h"
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>
#include <cmath>

namespace v4w::gui {
namespace {
int decimalsFor(float step) {
    int decimals = 0;
    double scaled = step;
    while (decimals < 6 && std::abs(scaled - std::round(scaled)) > 1e-9) {
        scaled *= 10.0;
        ++decimals;
    }
    return decimals;
}
}  // namespace

DebugDialog::DebugDialog(DaemonClient *client, QWidget *parent)
    : QDialog(parent), client_(client) {
    setObjectName("debugDialog");
    setWindowTitle("V4W4L · 调试控制台");
    resize(760, 640);
    auto *root = new QVBoxLayout(this);

    auto *intro = new QLabel("调试模式：以下为效果算法内部参数，仅供实验与排查；它们不属于预设，"
                             "也不会随音效文件保存。改动只影响本机，重启后仍保留（state.json）。");
    intro->setWordWrap(true);
    root->addWidget(intro);

    auto *tabs = new QTabWidget;
    root->addWidget(tabs, 1);

    for (const auto &spec : v4w::kDebugSpecs) {
        QString group = QString::fromUtf8(spec.group);
        if (!groups_.contains(group)) groups_ << group;
    }
    for (const auto &group : groups_) {
        auto *page = new QWidget;
        auto *pageLayout = new QVBoxLayout(page);
        auto *reset = new QPushButton("恢复本组默认");
        reset->setObjectName("debugResetGroup");
        pageLayout->addWidget(reset, 0, Qt::AlignRight);
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto *formHost = new QWidget;
        auto *form = new QFormLayout(formHost);
        form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        for (const auto &spec : v4w::kDebugSpecs) {
            if (QString::fromUtf8(spec.group) != group) continue;
            auto *spin = new QDoubleSpinBox;
            spin->setObjectName(QString("debug_") + spec.key);
            spin->setRange(spec.min, spec.max);
            spin->setDecimals(decimalsFor(spec.step));
            spin->setSingleStep(spec.step);
            spin->setValue(spec.def);
            spin->setKeyboardTracking(false);
            spin->setToolTip(QString::fromUtf8(spec.tip));
            spins_.insert(QString::fromLatin1(spec.key), spin);
            form->addRow(QString::fromUtf8(spec.label), spin);
            connect(spin, &QDoubleSpinBox::valueChanged, this, [this](double) {
                if (!updating_) sendCurrent();
            });
        }
        scroll->setWidget(formHost);
        pageLayout->addWidget(scroll, 1);
        connect(reset, &QPushButton::clicked, this, [this, group] { resetGroup(group); });
        tabs->addTab(page, group);
    }

    auto *jsonPage = new QWidget;
    auto *jsonLayout = new QVBoxLayout(jsonPage);
    raw_ = new QPlainTextEdit;
    raw_->setObjectName("debugJson");
    raw_->setPlaceholderText("{\"eq_q\": 4.0, ...}  — 可以直接编辑当前全部 debug 参数并应用");
    jsonLayout->addWidget(raw_, 1);
    auto *jsonButtons = new QHBoxLayout;
    auto *reload = new QPushButton("从当前参数生成");
    auto *apply = new QPushButton("应用文本中的 JSON");
    jsonButtons->addWidget(reload);
    jsonButtons->addWidget(apply);
    jsonButtons->addStretch();
    jsonLayout->addLayout(jsonButtons);
    connect(reload, &QPushButton::clicked, this, &DebugDialog::fillJsonFromSpins);
    connect(apply, &QPushButton::clicked, this, &DebugDialog::applyJsonFromText);
    tabs->addTab(jsonPage, "JSON");

    auto *footer = new QHBoxLayout;
    status_ = new QLabel("控制端同步后修改会立即生效。");
    status_->setObjectName("debugStatus");
    status_->setWordWrap(true);
    auto *refresh = new QPushButton("读取后端状态");
    auto *resetAllButton = new QPushButton("全部恢复默认");
    resetAllButton->setObjectName("debugResetAll");
    auto *close = new QPushButton("关闭");
    footer->addWidget(status_, 1);
    footer->addWidget(refresh);
    footer->addWidget(resetAllButton);
    footer->addWidget(close);
    root->addLayout(footer);
    connect(refresh, &QPushButton::clicked, this, [this] {
        client_->refresh();
        status_->setText("已请求读取后端实际状态。");
    });
    connect(resetAllButton, &QPushButton::clicked, this, &DebugDialog::resetAll);
    connect(close, &QPushButton::clicked, this, &QDialog::close);

    fillJsonFromSpins();
}

void DebugDialog::applyState(const QJsonObject &state) {
    const QJsonObject debug = state.value("debug").toObject();
    if (debug.isEmpty()) return;
    updating_ = true;
    for (auto it = spins_.begin(); it != spins_.end(); ++it) {
        if (!debug.contains(it.key())) continue;
        QSignalBlocker block(it.value());
        it.value()->setValue(debug.value(it.key()).toDouble(it.value()->value()));
    }
    updating_ = false;
    if (!raw_->hasFocus()) fillJsonFromSpins();
}

QJsonObject DebugDialog::currentDebug() const {
    QJsonObject out;
    for (const auto &spec : v4w::kDebugSpecs) {
        if (auto *spin = spins_.value(QString::fromLatin1(spec.key)))
            out.insert(QString::fromLatin1(spec.key), spin->value());
    }
    return out;
}

void DebugDialog::sendCurrent() {
    if (!client_) return;
    if (!client_->synchronized()) {
        if (status_) status_->setText("控制端尚未同步，改动没有提交；稍后会自动同步，再拖动一次即可。");
        return;
    }
    client_->patch("debug", currentDebug());
    if (status_) status_->setText("已提交到控制端，等待后端确认……");
}

void DebugDialog::fillJsonFromSpins() {
    if (!raw_) return;
    raw_->setPlainText(QString::fromUtf8(
        QJsonDocument(currentDebug()).toJson(QJsonDocument::Indented)));
}

void DebugDialog::applyJsonFromText() {
    if (!client_ || !raw_) return;
    QJsonParseError error{};
    const auto doc = QJsonDocument::fromJson(raw_->toPlainText().toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        status_->setText("JSON 解析失败：" + error.errorString());
        return;
    }
    const QJsonObject patch = doc.object();
    if (patch.isEmpty()) {
        status_->setText("JSON 对象为空，未发送。");
        return;
    }
    client_->command({{"cmd", "set"}, {"debug", patch}},
                     [this](bool ok, const auto &reply) {
                         if (ok) { status_->setText("调试参数已应用。"); return; }
                         const QString error = reply.value("error").toString("未知错误");
                         status_->setText(error == "尚未同步" ? "控制端尚未同步，未发送。"
                                                              : "后端拒绝：" + error);
                     });
}

void DebugDialog::resetGroup(const QString &group) {
    updating_ = true;
    for (const auto &spec : v4w::kDebugSpecs) {
        if (QString::fromUtf8(spec.group) != group) continue;
        if (auto *spin = spins_.value(QString::fromLatin1(spec.key))) {
            QSignalBlocker block(spin);
            spin->setValue(spec.def);
        }
    }
    updating_ = false;
    sendCurrent();
}

void DebugDialog::resetAll() {
    updating_ = true;
    for (const auto &spec : v4w::kDebugSpecs) {
        if (auto *spin = spins_.value(QString::fromLatin1(spec.key))) {
            QSignalBlocker block(spin);
            spin->setValue(spec.def);
        }
    }
    updating_ = false;
    sendCurrent();
    fillJsonFromSpins();
    status_->setText("已恢复全部内部参数默认值并提交。");
}
}
