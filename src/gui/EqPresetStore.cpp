// SPDX-License-Identifier: GPL-3.0-only
#include "EqPresetStore.h"
#include "../core/VpfPreset.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QDir>
#include <QSaveFile>
#include <QtEndian>
#include <bit>
#include <cmath>
#include <limits>
namespace v4w::gui {
bool EqPresetStore::parseGains(const QJsonArray &a, eq::Gains &out, QString &error) {
    if (a.size() != int(eq::kBandCount)) { error = "EQ 必须恰好包含 18 段线性增益"; return false; }
    eq::Gains values{};
    for (int i=0; i<a.size(); ++i) {
        const double n=a[i].toDouble(-1);
        if (!a[i].isDouble() || !std::isfinite(n) || n<0 || n>std::numeric_limits<float>::max()) {
            error="EQ 线性增益必须为有限、非负且可表示为 float 的数值"; return false;
        }
        values[i]=float(n);
    }
    out=values; return true;
}
QJsonArray EqPresetStore::jsonGains(const eq::Gains &g) { QJsonArray a; for (float x:g) a.append(double(x)); return a; }
bool EqPresetStore::read(const QString &path, eq::Gains &gains, QString &error) {
    QFile file(path); if (!file.open(QIODevice::ReadOnly)) { error=file.errorString(); return false; }
    if (file.size()>4*1024*1024) { error="预设文件过大"; return false; }
    auto bytes=file.readAll();
    if (path.endsWith(".vpf",Qt::CaseInsensitive)) {
        v4w::VpfPreset validated;
        if (!v4w::load_vpf(path.toStdString(),validated)) { error="无法识别 VPF 版本或文件长度"; return false; }
        // load_vpf intentionally skips gains when EQ is disabled. Read the raw
        // table only after the shared reader has validated its exact variant.
        const int payload=bytes.size()-18;
        const int offset=18+(payload==796?624:608);
        QJsonArray a;
        for(int i=0;i<18;++i) {
            const auto raw=qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(bytes.constData()+offset+4*i));
            a.append(double(std::bit_cast<float>(raw)));
        }
        return parseGains(a,gains,error);
    }
    QJsonParseError e; auto doc=QJsonDocument::fromJson(bytes,&e);
    if(e.error!=QJsonParseError::NoError || !doc.isObject()) { error="JSON 解析失败："+e.errorString(); return false; }
    const auto o=doc.object(); const auto format=o.value("format").toString(); const int version=o.value("version").toInt();
    if(!((format=="v4w4l-eq-preset" && version==1) || (format=="v4w4l-preset" && (version==1||version==2)))) {
        error="不是受支持的 EQ / V4W4L 配置格式"; return false;
    }
    return parseGains(o.value("eq_gains").toArray(),gains,error);
}
bool EqPresetStore::save(const QString &path,const eq::Gains &g,QString &error) {
    QSaveFile file(path); if(!file.open(QIODevice::WriteOnly)) { error=file.errorString(); return false; }
    const auto bytes=QJsonDocument(QJsonObject{{"format","v4w4l-eq-preset"},{"version",1},{"eq_gains",jsonGains(g)}}).toJson();
    if(file.write(bytes)!=bytes.size() || !file.commit()) { error=file.errorString(); return false; } return true;
}
}
