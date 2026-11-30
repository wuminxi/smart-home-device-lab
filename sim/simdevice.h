#pragma once

#include "common/protocol.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QString>

class QTimer;

// 一台虚拟设备：持有自己的状态、数据生成规则和通信行为（应答延迟/应答模式）。
// 它通过 frameReady 信号把报文交给 SimServer 广播，绝不直接动界面控件。
class SimDevice : public QObject
{
    Q_OBJECT

public:
    enum class Pattern { Fixed, Random, Sine, Rising };
    enum class AckMode { Ok, Nak, Silent };

    SimDevice(const QString& id, const QString& devType, const QString& name,
              const QString& room, QObject* parent = nullptr);

    QString deviceId() const { return m_id; }
    QString devType() const { return m_devType; }
    QString name() const { return m_name; }
    void setName(const QString& v) { m_name = v; emit stateChanged(); }
    QString room() const { return m_room; }
    void setRoom(const QString& v) { m_room = v; emit stateChanged(); }

    int intervalSec() const { return m_intervalSec; }
    void setIntervalSec(int sec);
    Pattern pattern() const { return m_pattern; }
    void setPattern(Pattern p);
    double amplitude() const { return m_amplitude; }
    void setAmplitude(double amp) { m_amplitude = amp; }
    AckMode ackMode() const { return m_ackMode; }
    void setAckMode(AckMode m) { m_ackMode = m; }
    int delayMs() const { return m_delayMs; }
    void setDelayMs(int ms) { m_delayMs = ms; }
    bool isOnline() const { return m_online; }
    void setOnline(bool online);
    bool isBusy() const { return m_busy; }

    QJsonObject state() const { return m_state; }
    QString stateText() const;
    qint64 lastReportTs() const { return m_lastReportTs; }

    QJsonObject registerPayload() const;
    // 注册后先给监控端一帧当前值，避免界面空着等下一个周期。
    void forceReport();

signals:
    void frameReady(const QByteArray& frame);
    void stateChanged();
    void onlineChanged(bool online);
    void busyChanged(bool busy);
    void logMessage(const QString& text);

public slots:
    void handleControl(const sh::Msg& msg);

private slots:
    void onReportTick();
    void onHeartbeatTick();

private:
    void emitMsg(const sh::Msg& msg);
    double nextMetric(double base);
    void recomputeState();
    void applyCommand(const QString& command, const QJsonObject& params, int* code,
                      QString* message);

    QString m_id;
    QString m_devType;
    QString m_name;
    QString m_room;

    int m_intervalSec = 2;
    Pattern m_pattern = Pattern::Random;
    double m_amplitude = 3.0;
    AckMode m_ackMode = AckMode::Ok;
    int m_delayMs = 200;
    bool m_online = true;
    bool m_busy = false;
    bool m_power = true;   // 灯具/空调/插座/风扇的开关状态
    bool m_locked = true;  // 门锁的锁止状态

    QJsonObject m_state;
    qint64 m_seq = 0;
    qint64 m_lastReportTs = 0;
    double m_metric = 50.0;
    double m_base = 50.0; // 数据规则围绕它波动：命令改值后基准跟着走
    double m_phase = 0.0;
    double m_step = 0.0;

    QTimer* m_reportTimer = nullptr;
    QTimer* m_heartbeatTimer = nullptr;
    QElapsedTimer m_uptime;
};
