// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../core/EqResponse.h"
#include <QJsonArray>
#include <QString>
namespace v4w::gui {
class EqPresetStore {
public:
    static bool read(const QString &path, eq::Gains &gains, QString &error);
    static bool save(const QString &path, const eq::Gains &gains, QString &error);
    static bool parseGains(const QJsonArray &array, eq::Gains &gains, QString &error);
    static QJsonArray jsonGains(const eq::Gains &gains);
};
}
