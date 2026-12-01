#include "monitor/alarmwatcher.h"

#include "common/devicespec.h"
#include "monitor/rulesengine.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>

namespace {

constexpr qint64 kSuppressMs = 5 * 60 * 1000; // 同设备同级别 5 分钟内只报一次

} // namespace

AlarmWatcher::AlarmWatcher(QObject* parent) : QObject(parent) {}

QString AlarmWatcher::storagePath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/alarms.json");
}

void AlarmWatcher::load()
{
    // 先用规格表铺默认区间，再用配置文件覆盖，保证新增设备类型也有阈值
    for (const sh::DeviceSpec& spec : sh::deviceSpecs())
        setLimit(spec.type, spec.min, spec.max, 10);

    QFile file(storagePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        save();
        return;
    }
    const QJsonArray arr = QJsonDocument::fromJson(file.readAll()).array();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        const QString type = o.value(QStringLiteral("type")).toString();
        if (type.isEmpty())
            continue;
        setLimit(type, o.value(QStringLiteral("low")).toDouble(),
                 o.value(QStringLiteral("high")).toDouble(),
                 o.value(QStringLiteral("warn")).toInt(10));
    }
}

bool AlarmWatcher::save() const
{
    const QString path = storagePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    QJsonArray arr;
    QHash<QString, AlarmLimit>::const_iterator it = m_limits.constBegin();
    for (; it != m_limits.constEnd(); ++it) {
        arr.append(QJsonObject{{QStringLiteral("type"), it->devType},
                               {QStringLiteral("low"), it->low},
                               {QStringLiteral("high"), it->high},
                               {QStringLiteral("warn"), it->warnPct}});
    }
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

AlarmLimit AlarmWatcher::limitOf(const QString& devType) const
{
    return m_limits.value(devType, AlarmLimit{devType, 0, 100, 10});
}

void AlarmWatcher::setLimit(const QString& devType, double low, double high, int warnPct)
{
    AlarmLimit limit;
    limit.devType = devType;
    limit.low = qMin(low, high);
    limit.high = qMax(low, high);
    limit.warnPct = qBound(0, warnPct, 50);
    m_limits.insert(devType, limit);
}

void AlarmWatcher::clearSuppression()
{
    m_lastEmit.clear();
    m_lastLevel.clear();
}

int AlarmWatcher::check(const QVector<AlarmSample>& samples, QVector<AlarmHit>* hits)
{
    if (!hits)
        return 0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int count = 0;

    for (const AlarmSample& s : samples) {
        if (!s.online)
            continue;
        const sh::DeviceSpec* spec = sh::specOf(s.devType);
        if (!spec || spec->metricKey.isEmpty() || !s.state.contains(spec->metricKey))
            continue;
        // 关机状态下亮度、风速这类指标本来就归零，不按越界处理，避免误报
        if (s.state.contains(QStringLiteral("power"))
            && s.state.value(QStringLiteral("power")).toInt() == 0) {
            continue;
        }
        const AlarmLimit limit = limitOf(s.devType);
        // 量程被用户改成 0 宽（例如开关量）时跳过，避免每次都判越界
        if (limit.high - limit.low < 1e-9)
            continue;

        const double value = s.state.value(spec->metricKey).toDouble();
        const double span = limit.high - limit.low;
        const double margin = span * limit.warnPct / 100.0;

        const QString label = spec->sliderLabel.isEmpty()
                                  ? RulesEngine::metricLabel(spec->metricKey)
                                  : spec->sliderLabel;
        const QString shown = QString::number(value, 'f', spec->decimals) + spec->unit;
        const QString upper = QString::number(limit.high, 'f', spec->decimals) + spec->unit;
        const QString lower = QString::number(limit.low, 'f', spec->decimals) + spec->unit;

        QString level;
        QString detail;
        if (value > limit.high) {
            level = QStringLiteral("ERROR");
            detail = QStringLiteral("%1 越过上限 %2，当前 %3").arg(label, upper, shown);
        } else if (value < limit.low) {
            level = QStringLiteral("ERROR");
            detail = QStringLiteral("%1 低于下限 %2，当前 %3").arg(label, lower, shown);
        } else if (value > limit.high - margin) {
            level = QStringLiteral("WARN");
            detail = QStringLiteral("%1 接近上限 %2，当前 %3").arg(label, upper, shown);
        } else if (value < limit.low + margin) {
            level = QStringLiteral("WARN");
            detail = QStringLiteral("%1 接近下限 %2，当前 %3").arg(label, lower, shown);
        } else {
            continue;
        }

        // 同一台设备 5 分钟内只报一次；只有从 WARN 升到 ERROR 才允许再报
        const QString key = s.id;
        const qint64 lastTs = m_lastEmit.value(key, 0);
        if (lastTs > 0 && now - lastTs < kSuppressMs) {
            const QString lastLevel = m_lastLevel.value(key);
            const bool upgrade = level == QLatin1String("ERROR")
                                 && lastLevel == QLatin1String("WARN");
            if (!upgrade)
                continue;
        }
        m_lastEmit.insert(key, now);
        m_lastLevel.insert(key, level);

        AlarmHit hit;
        hit.deviceId = s.id;
        hit.devType = s.devType;
        hit.metric = spec->metricKey;
        hit.level = level;
        hit.value = value;
        hit.detail = detail;
        hits->append(hit);
        ++count;
    }
    return count;
}
