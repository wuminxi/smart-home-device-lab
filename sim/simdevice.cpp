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
    return 24.5; // sensor 温度基准
}

double clampFor(const QString& type, double v)
{
    if (type == QLatin1String("sensor"))
        return qBound(5.0, v, 45.0);
    return qBound(0.0, v, 100.0);
}

} // namespace

SimDevice::SimDevice(const QString& id, const QString& devType, const QString& name,
                     const QString& room, QObject* parent)
    : QObject(parent), m_id(id), m_devType(devType), m_name(name), m_room(room)
{
    m_metric = baseFor(m_devType);
    if (m_devType == QLatin1String("sensor"))
        m_amplitude = 1.2;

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
    m_metric = nextMetric(baseFor(m_devType));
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
        m_state.insert(QStringLiteral("power"), m_metric > 1.0 ? 1 : 0);
        m_state.insert(QStringLiteral("brightness"), int(m_metric));
    } else if (m_devType == QLatin1String("curtain")) {
        m_state.insert(QStringLiteral("position"), int(m_metric));
        m_state.insert(QStringLiteral("moving"), 0);
    } else {
        const double temp = qRound(m_metric * 10.0) / 10.0;
        const double hum = qBound(20.0, 55.0 + (m_metric - baseFor(m_devType)) * 1.5, 90.0);
        m_state.insert(QStringLiteral("temperature"), temp);
        m_state.insert(QStringLiteral("humidity"), qRound(hum));
    }
}

QString SimDevice::stateText() const
{
    if (m_devType == QLatin1String("light")) {
        if (m_state.value(QStringLiteral("power")).toInt() == 0)
            return QStringLiteral("关闭");
        return QStringLiteral("开 · 亮度 %1%")
            .arg(m_state.value(QStringLiteral("brightness")).toInt());
    }
    if (m_devType == QLatin1String("curtain"))
        return QStringLiteral("开度 %1%").arg(m_state.value(QStringLiteral("position")).toInt());
    return QStringLiteral("%1℃ / 湿度 %2%")
        .arg(m_state.value(QStringLiteral("temperature")).toDouble(), 0, 'f', 1)
        .arg(m_state.value(QStringLiteral("humidity")).toInt());
}

void SimDevice::applyCommand(const QString& command, const QJsonObject& params, int* code,
                             QString* message)
{
    *code = int(sh::ErrCode::Ok);
    *message = sh::errText(0);

    if (command == QLatin1String("get_state")) {
        return;
    }
    if (command == QLatin1String("switch")) {
        if (m_devType != QLatin1String("light")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 switch 命令");
            return;
        }
        const bool on = params.value(QStringLiteral("on")).toInt() != 0;
        if (!on)
            m_metric = 0.0;
        else if (m_metric < 1.0)
            m_metric = baseFor(m_devType);
    } else if (command == QLatin1String("set_brightness")) {
        if (m_devType != QLatin1String("light")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_brightness 命令");
            return;
        }
        m_metric = clampFor(m_devType, params.value(QStringLiteral("value")).toDouble());
    } else if (command == QLatin1String("set_position")) {
        if (m_devType != QLatin1String("curtain")) {
            *code = int(sh::ErrCode::Unsupported);
            *message = QStringLiteral("该设备不支持 set_position 命令");
            return;
        }
        m_metric = clampFor(m_devType, params.value(QStringLiteral("value")).toDouble());
    } else {
        *code = int(sh::ErrCode::Unsupported);
        *message = QStringLiteral("未知命令 %1").arg(command);
        return;
    }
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
