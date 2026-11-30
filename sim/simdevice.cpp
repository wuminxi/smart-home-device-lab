#include "sim/simdevice.h"

#include <QDateTime>
#include <QRandomGenerator>
#include <QTimer>

#include <cmath>

namespace {

double baseFor(const QString& type)
{
    if (type == QLatin1String("light")) return 60.0;
    if (type == QLatin1String("curtain")) return 40.0;
    if (type == QLatin1String("aircon")) return 26.0;
    if (type == QLatin1String("plug")) return 800.0;
    if (type == QLatin1String("lock")) return 85.0;
    if (type == QLatin1String("fan")) return 50.0;
    return 24.5; // sensor 温度基准
}

double clampFor(const QString& type, double v)
{
    if (type == QLatin1String("sensor"))
        return qBound(5.0, v, 45.0);
    if (type == QLatin1String("aircon"))
        return qBound(16.0, v, 30.0);
    if (type == QLatin1String("plug"))
        return qBound(0.0, v, 3000.0);
    return qBound(0.0, v, 100.0);
}

// 这几类设备关机后指标应当归零，否则曲线会在"关机"状态下继续画着功率/风速。
bool metricGatedByPower(const QString& type)
{
    return type == QLatin1String("light") || type == QLatin1String("plug")
           || type == QLatin1String("fan");
}

bool switchable(const QString& type)
{
    return type == QLatin1String("light") || type == QLatin1String("aircon")
           || type == QLatin1String("plug") || type == QLatin1String("fan");
}

} // namespace

SimDevice::SimDevice(const QString& id, const QString& devType, const QString& name,
                     const QString& room, QObject* parent)
    : QObject(parent), m_id(id), m_devType(devType), m_name(name), m_room(room)
{
    m_metric = baseFor(m_devType);
    m_base = m_metric;
    if (m_devType == QLatin1String("sensor"))
        m_amplitude = 1.2;
    else if (m_devType == QLatin1String("aircon"))
        m_amplitude = 0.8;
    else if (m_devType == QLatin1String("plug"))
        m_amplitude = 120.0;
    else if (m_devType == QLatin1String("lock"))
        m_amplitude = 1.5;
    else if (m_devType == QLatin1String("fan"))
        m_amplitude = 8.0;

    m_reportTimer = new QTimer(this);
    m_reportTimer->setInterval(m_intervalSec * 1000);
    connect(m_reportTimer, &QTimer::timeout, this, &SimDevice::onReportTick);

    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(3000);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &SimDevice::onHeartbeatTick);

    m_uptime.start();
    recomputeState();
    m_reportTimer->start();
    m_heartbeatTimer->start();
}

void SimDevice::setIntervalSec(int sec)
{
    m_intervalSec = qBound(1, sec, 60);
    if (m_reportTimer)
        m_reportTimer->setInterval(m_intervalSec * 1000);
}

void SimDevice::setPattern(Pattern p)
{
    m_pattern = p;
    m_phase = 0.0;
    m_step = 0.0;
}

void SimDevice::setOnline(bool online)
{
    if (m_online == online)
        return;
    m_online = online;
    if (online) {
        m_reportTimer->start();
        m_heartbeatTimer->start();
        forceReport();
    } else {
        m_reportTimer->stop();
        m_heartbeatTimer->stop();
        m_busy = false;
        emit busyChanged(false);
    }
    emit onlineChanged(online);
    emit stateChanged();
    qInfo() << "device" << m_id << (online ? "上线" : "离线");
}

QJsonObject SimDevice::registerPayload() const
{
    QJsonObject p;
    p.insert(QStringLiteral("dev_type"), m_devType);
    p.insert(QStringLiteral("name"), m_name);
    p.insert(QStringLiteral("room"), m_room);
    return p;
}

void SimDevice::forceReport()
{
    if (!m_online)
        return;
    recomputeState();
    m_lastReportTs = QDateTime::currentMSecsSinceEpoch();
    emitMsg(sh::makeTelemetry(m_id, ++m_seq, m_lastReportTs, m_state));
    emit stateChanged();
}

void SimDevice::onReportTick()
{
    if (!m_online)
        return;
    if (!m_power && metricGatedByPower(m_devType))
        m_metric = 0.0;
    else
        m_metric = nextMetric(m_base);
    recomputeState();
    m_lastReportTs = QDateTime::currentMSecsSinceEpoch();
    emitMsg(sh::makeTelemetry(m_id, ++m_seq, m_lastReportTs, m_state));
    emit stateChanged();
}

void SimDevice::onHeartbeatTick()
{
    if (!m_online)
        return;
    emitMsg(sh::makeHeartbeat(m_id, ++m_seq, QDateTime::currentMSecsSinceEpoch(),
                              m_uptime.elapsed()));
}

double SimDevice::nextMetric(double base)
{
    double v = base;
    switch (m_pattern) {
    case Pattern::Fixed:
        v = base;
        break;
    case Pattern::Random:
        v = base + QRandomGenerator::global()->bounded(2.0 * m_amplitude) - m_amplitude;
        break;
    case Pattern::Sine:
        v = base + m_amplitude * std::sin(m_phase);
        m_phase += 0.25;
        break;
    case Pattern::Rising:
        m_step += 2.0;
        if (m_step > 40.0)
            m_step = 0.0;
        v = base + m_step;
        break;
    }
    return clampFor(m_devType, v);
}

void SimDevice::recomputeState()
{
    if (m_devType == QLatin1String("light")) {
        m_state.insert(QStringLiteral("power"), (m_power && m_metric > 1.0) ? 1 : 0);
        m_state.insert(QStringLiteral("brightness"), m_power ? int(m_metric) : 0);
    } else if (m_devType == QLatin1String("curtain")) {
        m_state.insert(QStringLiteral("position"), int(m_metric));
        m_state.insert(QStringLiteral("moving"), 0);
    } else if (m_devType == QLatin1String("sensor")) {
        const double temp = qRound(m_metric * 10.0) / 10.0;
        const double hum = qBound(20.0, 55.0 + (m_metric - baseFor(m_devType)) * 1.5, 90.0);
        m_state.insert(QStringLiteral("temperature"), temp);
        m_state.insert(QStringLiteral("humidity"), qRound(hum));
    } else if (m_devType == QLatin1String("aircon")) {
        const int target = int(qRound(m_metric));
        m_state.insert(QStringLiteral("power"), m_power ? 1 : 0);
        m_state.insert(QStringLiteral("target_temp"), target);
        m_state.insert(QStringLiteral("mode"),
                       target <= 26 ? QStringLiteral("制冷") : QStringLiteral("制热"));
        m_state.insert(QStringLiteral("room_temp"), qRound((m_metric + 1.2) * 10.0) / 10.0);
    } else if (m_devType == QLatin1String("plug")) {
        m_state.insert(QStringLiteral("power"), m_power ? 1 : 0);
        m_state.insert(QStringLiteral("watt"), qRound(m_power ? m_metric : 0.0));
    } else if (m_devType == QLatin1String("lock")) {
        m_state.insert(QStringLiteral("locked"), m_locked ? 1 : 0);
        m_state.insert(QStringLiteral("battery"), int(qRound(m_metric)));
    } else if (m_devType == QLatin1String("fan")) {
        m_state.insert(QStringLiteral("power"), m_power ? 1 : 0);
        m_state.insert(QStringLiteral("speed"), int(qRound(m_power ? m_metric : 0.0)));
    }
}

QString SimDevice::stateText() const
{
    return sh::stateSummary(m_devType, m_state);
}

void SimDevice::applyCommand(const QString& command, const QJsonObject& params, int* code,
                             QString* message)
{
    *code = int(sh::ErrCode::Ok);
    *message = sh::errText(0);

    if (command == QLatin1String("get_state"))
        return;

    if (command == QLatin1String("switch")) {
        if (!switchable(m_devType)) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("%1不支持 switch 命令").arg(sh::devTypeName(m_devType));
            return;
        }
        const bool on = params.value(QStringLiteral("on")).toInt() != 0;
        m_power = on;
        if (m_devType == QLatin1String("light")) {
            if (!on)
                m_metric = 0.0;
            else if (m_metric < 1.0)
                m_metric = baseFor(m_devType);
        } else if (metricGatedByPower(m_devType)) {
            m_metric = on ? baseFor(m_devType) : 0.0;
        }
    } else if (command == QLatin1String("set_brightness")) {
        if (m_devType != QLatin1String("light")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_brightness 命令");
            return;
        }
        m_metric = clampFor(m_devType, params.value(QStringLiteral("value")).toDouble());
        m_power = m_metric > 0;
    } else if (command == QLatin1String("set_position")) {
        if (m_devType != QLatin1String("curtain")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_position 命令");
            return;
        }
        m_metric = clampFor(m_devType, params.value(QStringLiteral("value")).toDouble());
    } else if (command == QLatin1String("set_temperature")) {
        if (m_devType != QLatin1String("aircon")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_temperature 命令");
            return;
        }
        m_metric = clampFor(m_devType, params.value(QStringLiteral("value")).toDouble());
        m_power = true;
    } else if (command == QLatin1String("set_speed")) {
        if (m_devType != QLatin1String("fan")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_speed 命令");
            return;
        }
        m_metric = clampFor(m_devType, params.value(QStringLiteral("value")).toDouble());
        m_power = m_metric > 0;
    } else if (command == QLatin1String("set_lock")) {
        if (m_devType != QLatin1String("lock")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_lock 命令");
            return;
        }
        m_locked = params.value(QStringLiteral("locked")).toInt() != 0;
    } else {
        *code = int(sh::ErrCode::Unsupported);
        *message = QStringLiteral("未知命令 %1").arg(command);
        return;
    }
    // 命令生效后把基准挪到新值，后续上报围绕新值波动，而不是被默认基准拉回去。
    m_base = m_metric;
    recomputeState();
    emit stateChanged();
}

void SimDevice::handleControl(const sh::Msg& msg)
{
    const QString command = msg.payload.value(QStringLiteral("command")).toString();
    emit logMessage(QStringLiteral("↓ [%1] 收到命令 %2 (seq=%3)")
                        .arg(m_id, command, QString::number(msg.seq)));

    if (!m_online) {
        qWarning() << "device" << m_id << "offline, drop control";
        return;
    }

    if (m_busy) {
        emitMsg(sh::makeAck(m_id, msg.seq, QDateTime::currentMSecsSinceEpoch(),
                            int(sh::ErrCode::DeviceBusy), sh::errText(2), m_state));
        return;
    }

    int code = int(sh::ErrCode::Ok);
    QString message = sh::errText(0);
    const QJsonObject params = msg.payload.value(QStringLiteral("params")).toObject();
    applyCommand(command, params, &code, &message);

    if (m_ackMode == AckMode::Nak) {
        code = int(sh::ErrCode::Internal);
        message = QStringLiteral("模拟执行失败（配置为 NAK）");
    }

    m_busy = true;
    emit busyChanged(true);
    QTimer::singleShot(700, this, [this]() {
        m_busy = false;
        emit busyChanged(false);
    });

    // 状态变化立即上报一帧，监控端不用等下一个周期才能看到反馈。
    if (code == int(sh::ErrCode::Ok)) {
        m_metric = clampFor(m_devType, m_metric);
        m_lastReportTs = QDateTime::currentMSecsSinceEpoch();
        emitMsg(sh::makeTelemetry(m_id, ++m_seq, m_lastReportTs, m_state));
    }

    if (m_ackMode == AckMode::Silent) {
        emit logMessage(QStringLiteral("… [%1] 按配置不应答 seq=%2")
                            .arg(m_id, QString::number(msg.seq)));
        return;
    }

    const QString id = m_id;
    const qint64 seq = msg.seq;
    const int delay = m_delayMs;
    QTimer::singleShot(delay, this, [this, id, seq, code, message]() {
        emitMsg(sh::makeAck(id, seq, QDateTime::currentMSecsSinceEpoch(), code, message,
                            m_state));
    });
}

void SimDevice::emitMsg(const sh::Msg& msg)
{
    const QByteArray frame = sh::toFrame(msg);
    emit frameReady(frame);
    emit logMessage(QStringLiteral("↑ [%1] %2")
                        .arg(msg.deviceId, QString::fromUtf8(frame).trimmed()));
}
