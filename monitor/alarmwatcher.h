#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

// 一类设备的告警区间：超出 [low, high] 记 ERROR，进入两端 warnPct% 的余量带记 WARN
struct AlarmLimit {
    QString devType;
    double low = 0;
    double high = 100;
    int warnPct = 10;
};

// 一帧遥测算出来的告警，交给界面写事件与告警记录
struct AlarmHit {
    QString deviceId;
    QString devType;
    QString metric;
    QString level; // WARN / ERROR
    double value = 0;
    QString detail;
};

struct AlarmSample {
    QString id;
    QString devType;
    bool online = false;
    QJsonObject state;
};

// 阈值告警：按设备量程判断是否越界/接近边界，同设备同级别 5 分钟内只报一次。
class AlarmWatcher : QObject
{
    Q_OBJECT

public:
    explicit AlarmWatcher(QObject* parent = nullptr);

    QString storagePath() const;
    void load();
    bool save() const;

    QHash<QString, AlarmLimit> limits() const { return m_limits; }
    AlarmLimit limitOf(const QString& devType) const;
    void setLimit(const QString& devType, double low, double high, int warnPct);

    // 对一帧设备快照做判定，命中的告警追加到 hits，返回条数
    int check(const QVector<AlarmSample>& samples, QVector<AlarmHit>* hits);
    void clearSuppression();

signals:
    void limitsChanged();

private:
    QHash<QString, AlarmLimit> m_limits;
    QHash<QString, qint64> m_lastEmit;    // deviceId -> 上次上报时间
    QHash<QString, QString> m_lastLevel;  // deviceId -> 上次级别，用来判断是否升级
};
