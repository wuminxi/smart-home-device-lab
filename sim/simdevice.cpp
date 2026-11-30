#include "sim/simdevice.h"

#include "common/devicespec.h"

#include <QDateTime>
#include <QRandomGenerator>
#include <QTimer>

#include <cmath>

namespace {

double baseFor(const QString& type)
{
    if (const sh::DeviceSpec* spec = sh::specOf(type))
        return spec->base;
    return 50.0;
}

double clampFor(const QString& type, double v)
{
    if (const sh::DeviceSpec* spec = sh::specOf(type))
        return qBound(spec->min, v, spec->max);
    return qBound(0.0, v, 100.0);
}

bool metricGatedByPower(const QString& type)
{
    if (const sh::DeviceSpec* spec = sh::specOf(type))
        return spec->gatedByPower;
    return false;
}

bool switchable(const QString& type)
{
    if (const sh::DeviceSpec* spec = sh::specOf(type))
        return spec->switchable;
    return false;
}

} // namespace

SimDevice::SimDevice(const QString& id, const QString& devType, const QString& name,
                     const QString& room, QObject* parent)
    : QObject(parent), m_id(id), m_devType(devType), m_name(name), m_room(room)
{
    m_metric = baseFor(m_devType);
    m_base = m_metric;
    if (const sh::DeviceSpec* spec = sh::specOf(m_devType))
        m_amplitude = spec->amplitude;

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
    const sh::DeviceSpec* spec = sh::specOf(m_devType);
    const int decimals = spec ? spec->decimals : 0;
    const double roundTo = decimals == 0 ? 1.0 : 10.0;
    const double v = qRound(m_metric * roundTo) / roundTo;
    // 关机时是否把指标置零由设备规格决定（灯具/插座/风扇/音量类都是零）。
    const double eff = (spec && spec->gatedByPower && !m_power) ? 0.0 : v;
    const int powerFlag = m_power ? 1 : 0;

    if (m_devType == QLatin1String("light")) {
        m_state.insert(QStringLiteral("power"), (m_power && eff > 1.0) ? 1 : 0);
        m_state.insert(QStringLiteral("brightness"), int(eff));
    } else if (m_devType == QLatin1String("curtain")) {
        m_state.insert(QStringLiteral("position"), int(eff));
        m_state.insert(QStringLiteral("moving"), 0);
    } else if (m_devType == QLatin1String("sensor")) {
        const double hum = qBound(20.0, 55.0 + (v - baseFor(m_devType)) * 1.5, 90.0);
        m_state.insert(QStringLiteral("temperature"), v);
        m_state.insert(QStringLiteral("humidity"), qRound(hum));
    } else if (m_devType == QLatin1String("aircon")) {
        const int target = int(qRound(v));
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("target_temp"), target);
        m_state.insert(QStringLiteral("mode"),
                       target <= 26 ? QStringLiteral("制冷") : QStringLiteral("制热"));
        m_state.insert(QStringLiteral("room_temp"), qRound((v + 1.2) * 10.0) / 10.0);
    } else if (m_devType == QLatin1String("plug")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("watt"), qRound(eff));
    } else if (m_devType == QLatin1String("lock")) {
        m_state.insert(QStringLiteral("locked"), m_locked ? 1 : 0);
        m_state.insert(QStringLiteral("battery"), int(qRound(v)));
    } else if (m_devType == QLatin1String("fan") || m_devType == QLatin1String("airpurifier")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("speed"), int(qRound(eff)));
        if (m_devType == QLatin1String("airpurifier")) {
            // 风速越高，PM2.5 越低，两个字段互相印证。
            m_state.insert(QStringLiteral("pm25"), int(qBound(3.0, 120.0 - eff * 1.1, 150.0)));
        }
    } else if (m_devType == QLatin1String("tv") || m_devType == QLatin1String("speaker")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("volume"), int(qRound(eff)));
    } else if (m_devType == QLatin1String("washer") || m_devType == QLatin1String("dishwasher")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("progress"), int(qRound(eff)));
    } else if (m_devType == QLatin1String("waterdispenser")
               || m_devType == QLatin1String("heater")
               || m_devType == QLatin1String("coffee")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("temperature"), int(qRound(v)));
    } else if (m_devType == QLatin1String("toilet")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("seat_temp"), v);
    } else if (m_devType == QLatin1String("dryingrack")) {
        m_state.insert(QStringLiteral("position"), int(qRound(v)));
        m_state.insert(QStringLiteral("moving"), 0);
    } else if (m_devType == QLatin1String("purifier")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("tds"), int(qRound(v)));
    } else if (m_devType == QLatin1String("projector")) {
        m_state.insert(QStringLiteral("power"), powerFlag);
        m_state.insert(QStringLiteral("brightness"), int(qRound(eff)));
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

    const sh::DeviceSpec* spec = sh::specOf(m_devType);

    if (command == QLatin1String("switch")) {
        if (!switchable(m_devType)) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("%1不支持 switch 命令").arg(sh::devTypeName(m_devType));
            return;
        }
        const bool on = params.value(QStringLiteral("on")).toInt() != 0;
        m_power = on;
        // 关机时指标归零；开机时回到该类型的默认基准。
        if (metricGatedByPower(m_devType) || m_metric < 1.0)
            m_metric = on ? baseFor(m_devType) : 0.0;
    } else if (command == QLatin1String("set_lock")) {
        if (m_devType != QLatin1String("lock")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_lock 命令");
            return;
        }
        m_locked = params.value(QStringLiteral("locked")).toInt() != 0;
    } else if (spec && spec->adjustable && command == spec->sliderCmd) {
        m_metric = clampFor(m_devType, params.value(QStringLiteral("value")).toDouble());
        if (spec->switchable)
            m_power = m_metric > 0;
    } else {
        *code = int(sh::ErrCode::Unsupported);
        *message = QStringLiteral("该设备（%1）不支持命令 %2")
                       .arg(sh::devTypeName(m_devType), command);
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
