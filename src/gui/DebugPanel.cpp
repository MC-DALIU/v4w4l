// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors
#include "DebugPanel.h"
#include "DaemonClient.h"
#include "ParameterControl.h"
#include "core/DebugParams.h"
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace v4w::gui {
DebugPanel::DebugPanel(DaemonClient *client, QWidget *parent)
    : QWidget(parent), client_(client) {
    setObjectName("debugPanel");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumHeight(520);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    auto *intro = new QLabel("高级：以下为效果算法内部参数（DebugTuning），仅供实验与排查；"
                             "它们属于当前音效预设，会随 JSON 预设一起保存和加载（VPF 兼容格式不含这些字段）。"
                             "拖动滑块可快速大范围试验，右侧输入框可直接键入精确值"
                             "（回车或离开输入框后生效），↺ 恢复该参数默认值。改动立即作用于正在处理的音频。");
    intro->setWordWrap(true);
    root->addWidget(intro);

    auto *tabs = new QTabWidget;
    root->addWidget(tabs, 1);

    for (const auto &spec : v4w::kDebugSpecs) {
        const QString group = QString::fromUtf8(spec.group);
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
            auto *control = new ParameterControl(spec.min, spec.max, spec.step, spec.def, QString());
            const QString key = QString::fromLatin1(spec.key);
            control->setObjectName("debug_" + key);
            control->setToolTip(QString::fromUtf8(spec.tip) +
                                "\n范围 " + QString::number(spec.min) + " … " + QString::number(spec.max) +
                                "，默认 " + QString::number(spec.def));
            controls_.insert(key, control);
            form->addRow(QString::fromUtf8(spec.label), control);
            control->onChanged = [this](double) {
                if (!updating_) sendCurrent();
            };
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
    connect(reload, &QPushButton::clicked, this, &DebugPanel::fillJsonFromSpins);
    connect(apply, &QPushButton::clicked, this, &DebugPanel::applyJsonFromText);
    tabs->addTab(jsonPage, "JSON");

    auto *footer = new QHBoxLayout;
    status_ = new QLabel("控制端同步后修改会立即生效，并写入当前预设。");
    status_->setObjectName("debugStatus");
    status_->setWordWrap(true);
    auto *refresh = new QPushButton("读取后端状态");
    auto *resetAllButton = new QPushButton("全部恢复默认");
    resetAllButton->setObjectName("debugResetAll");
    footer->addWidget(status_, 1);
    footer->addWidget(refresh);
    footer->addWidget(resetAllButton);
    root->addLayout(footer);
    connect(refresh, &QPushButton::clicked, this, [this] {
        client_->refresh();
        status_->setText("已请求读取后端实际状态。");
    });
    connect(resetAllButton, &QPushButton::clicked, this, &DebugPanel::resetAll);

    for (auto *button : findChildren<QPushButton *>()) {
        button->setAutoDefault(false);
        button->setDefault(false);
    }

    fillJsonFromSpins();
}

void DebugPanel::applyState(const QJsonObject &state) {
    const QJsonObject debug = state.value("debug").toObject();
    if (debug.isEmpty()) return;
    updating_ = true;
    for (auto it = controls_.begin(); it != controls_.end(); ++it) {
        if (!debug.contains(it.key())) continue;
        // Never overwrite a control the user is dragging or typing into: the
        // 1 Hz state push would otherwise snap a typed value back before the
        // edit was committed. It catches up as soon as editing stops.
        if (it.value()->editing()) continue;
        it.value()->setValue(debug.value(it.key()).toDouble(it.value()->value()));
    }
    updating_ = false;
    if (!raw_->hasFocus()) fillJsonFromSpins();
}

QJsonObject DebugPanel::currentDebug() const {
    QJsonObject out;
    for (const auto &spec : v4w::kDebugSpecs) {
        const QString key = QString::fromLatin1(spec.key);
        if (auto *control = controls_.value(key))
            out.insert(key, control->value());
    }
    return out;
}

void DebugPanel::sendCurrent() {
    if (!client_) return;
    if (!client_->synchronized()) {
        if (status_) status_->setText("控制端尚未同步，改动没有提交；稍后会自动同步，再调整一次即可。");
        return;
    }
    client_->patch("debug", currentDebug());
    if (onEdited) onEdited();
    if (status_) status_->setText("已提交到控制端，等待后端确认……");
}

void DebugPanel::fillJsonFromSpins() {
    if (!raw_) return;
    raw_->setPlainText(QString::fromUtf8(
        QJsonDocument(currentDebug()).toJson(QJsonDocument::Indented)));
}

void DebugPanel::applyJsonFromText() {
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
                         if (ok) {
                             if (onEdited) onEdited();
                             status_->setText("调试参数已应用。");
                             return;
                         }
                         const QString error = reply.value("error").toString("未知错误");
                         status_->setText(error == "尚未同步" ? "控制端尚未同步，未发送。"
                                                              : "后端拒绝：" + error);
                     });
}

void DebugPanel::resetGroup(const QString &group) {
    updating_ = true;
    for (const auto &spec : v4w::kDebugSpecs) {
        if (QString::fromUtf8(spec.group) != group) continue;
        if (auto *control = controls_.value(QString::fromLatin1(spec.key))) {
            control->setValue(spec.def);
        }
    }
    updating_ = false;
    sendCurrent();
}

void DebugPanel::resetAll() {
    updating_ = true;
    for (const auto &spec : v4w::kDebugSpecs) {
        if (auto *control = controls_.value(QString::fromLatin1(spec.key))) {
            control->setValue(spec.def);
        }
    }
    updating_ = false;
    sendCurrent();
    fillJsonFromSpins();
    status_->setText("已恢复全部内部参数默认值并提交。");
}
}
