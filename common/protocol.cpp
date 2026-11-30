#include "common/protocol.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>

namespace sh {

namespace {
constexpr int kMaxMetrics = 4;
}

QString typeToString(MsgType t)
{
    switch (t) {
    case MsgType::Register: return QStringLiteral("register");
    case MsgType::Telemetry: return QStringLiteral("telemetry");
    case MsgType::Heartbeat: return QStringLiteral("heartbeat");
    case MsgType::Control: return QStringLiteral("control");
    case MsgType::Ack: return QStringLiteral("ack");
    case MsgType::Error: return QStringLiteral("error");
    default: return QStringLiteral("unknown");
    }
}

MsgType typeFromString(const QString& text)
{
    if (text == QLatin1String("register")) return MsgType::Register;
    if (text == QLatin1String("telemetry")) return MsgType::Telemetry;
    if (text == QLatin1String("heartbeat")) return MsgType::Heartbeat;
    if (text == QLatin1String("control")) return MsgType::Control;
    if (text == QLatin1String("ack")) return MsgType::Ack;
    if (text == QLatin1String("error")) return MsgType::Error;
    return MsgType::Unknown;
}

QString errText(int code)
{
    switch (code) {
    case 0: return QStringLiteral("执行成功");
    case 1: return QStringLiteral("非法字段");
    case 2: return QStringLiteral("设备忙");
    case 3: return QStringLiteral("不支持的命令");
    case 4: return QStringLiteral("设备内部错误");
    case 5: return QStringLiteral("命令超时");
    case 6: return QStringLiteral("设备不存在");
    default: return QStringLiteral("未知错误码 %1").arg(code);
    }
}

Msg makeMsg(MsgType type, const QString& deviceId, qint64 seq, qint64 ts,
            const QJsonObject& payload)
{
    Msg m;
    m.type = type;
    m.typeText = typeToString(type);
    m.deviceId = deviceId;
    m.seq = seq;
    m.ts = ts > 0 ? ts : QDateTime::currentMSecsSinceEpoch();
    m.payload = payload;
    return m;
}

Msg makeRegister(const QString& id, const QString& devType, const QString& name,
                 const QString& room, qint64 seq, qint64 ts)
{
    QJsonObject p;
    p.insert(QStringLiteral("dev_type"), devType);
    p.insert(QStringLiteral("name"), name);
    p.insert(QStringLiteral("room"), room);
    return makeMsg(MsgType::Register, id, seq, ts, p);
}

Msg makeTelemetry(const QString& id, qint64 seq, qint64 ts, const QJsonObject& state)
{
    return makeMsg(MsgType::Telemetry, id, seq, ts, state);
}

Msg makeHeartbeat(const QString& id, qint64 seq, qint64 ts, qint64 uptimeMs)
{
    QJsonObject p;
    p.insert(QStringLiteral("uptime_ms"), double(uptimeMs));
    return makeMsg(MsgType::Heartbeat, id, seq, ts, p);
}

Msg makeControl(const QString& id, qint64 seq, qint64 ts, const QString& command,
                const QJsonObject& params)
{
    QJsonObject p;
    p.insert(QStringLiteral("command"), command);
    p.insert(QStringLiteral("params"), params);
    return makeMsg(MsgType::Control, id, seq, ts, p);
}

Msg makeAck(const QString& id, qint64 seq, qint64 ts, int code, const QString& message,
            const QJsonObject& state)
{
    QJsonObject p;
    p.insert(QStringLiteral("code"), code);
    p.insert(QStringLiteral("message"), message);
    p.insert(QStringLiteral("state"), state);
    return makeMsg(MsgType::Ack, id, seq, ts, p);
}

Msg makeError(const QString& id, qint64 seq, qint64 ts, int code, const QString& detail)
{
    QJsonObject p;
    p.insert(QStringLiteral("code"), code);
    p.insert(QStringLiteral("detail"), detail);
    return makeMsg(MsgType::Error, id, seq, ts, p);
}

QByteArray toFrame(const Msg& msg)
{
    QJsonObject o;
    o.insert(QStringLiteral("v"), 1);
    o.insert(QStringLiteral("type"),
             msg.typeText.isEmpty() ? typeToString(msg.type) : msg.typeText);
    o.insert(QStringLiteral("device_id"), msg.deviceId);
    o.insert(QStringLiteral("seq"), double(msg.seq));
    o.insert(QStringLiteral("ts"), double(msg.ts));
    o.insert(QStringLiteral("payload"), msg.payload);
    return QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
}

bool parseFrame(const QByteArray& frame, Msg* out, QString* error)
{
    QJsonParseError perr {};
    const QJsonDocument doc = QJsonDocument::fromJson(frame, &perr);
    if (!doc.isObject()) {
        if (error)
            *error = QStringLiteral("报文不是合法的 JSON 对象：%1").arg(perr.errorString());
        return false;
    }

    const QJsonObject o = doc.object();
    const QString typeText = o.value(QStringLiteral("type")).toString();
    if (typeText.isEmpty()) {
        if (error)
            *error = QStringLiteral("缺少 type 字段");
        return false;
    }

    const MsgType type = typeFromString(typeText);
    if (type == MsgType::Unknown) {
        if (error)
            *error = QStringLiteral("未知报文类型：%1").arg(typeText);
        return false;
    }

    const QString id = o.value(QStringLiteral("device_id")).toString();
    if (id.isEmpty()) {
        if (error)
            *error = QStringLiteral("缺少 device_id 字段");
        return false;
    }

    Msg m;
    m.type = type;
    m.typeText = typeText;
    m.deviceId = id;
    m.seq = qint64(o.value(QStringLiteral("seq")).toDouble());
    m.ts = qint64(o.value(QStringLiteral("ts")).toDouble());
    if (m.ts <= 0)
        m.ts = QDateTime::currentMSecsSinceEpoch();
    m.payload = o.value(QStringLiteral("payload")).toObject();

    if (out)
        *out = m;
    return true;
}

QString devTypeName(const QString& devType)
{
    if (devType == QLatin1String("light")) return QStringLiteral("灯具");
    if (devType == QLatin1String("curtain")) return QStringLiteral("窗帘");
    if (devType == QLatin1String("sensor")) return QStringLiteral("传感器");
    if (devType == QLatin1String("aircon")) return QStringLiteral("空调");
    if (devType == QLatin1String("plug")) return QStringLiteral("插座");
    if (devType == QLatin1String("lock")) return QStringLiteral("门锁");
    if (devType == QLatin1String("fan")) return QStringLiteral("风扇");
    return QStringLiteral("未知(%1)").arg(devType);
}

QString devTypeMetric(const QString& devType)
{
    if (devType == QLatin1String("light")) return QStringLiteral("brightness");
    if (devType == QLatin1String("curtain")) return QStringLiteral("position");
    if (devType == QLatin1String("sensor")) return QStringLiteral("temperature");
    if (devType == QLatin1String("aircon")) return QStringLiteral("target_temp");
    if (devType == QLatin1String("plug")) return QStringLiteral("watt");
    if (devType == QLatin1String("lock")) return QStringLiteral("battery");
    if (devType == QLatin1String("fan")) return QStringLiteral("speed");
    return QStringLiteral("value");
}

QString stateSummary(const QString& devType, const QJsonObject& state)
{
    if (devType == QLatin1String("light")) {
        if (state.value(QStringLiteral("power")).toInt() == 0)
            return QStringLiteral("关闭");
        return QStringLiteral("开 · 亮度 %1%")
            .arg(state.value(QStringLiteral("brightness")).toInt());
    }
    if (devType == QLatin1String("curtain"))
        return QStringLiteral("开度 %1%").arg(state.value(QStringLiteral("position")).toInt());
    if (devType == QLatin1String("sensor"))
        return QStringLiteral("%1℃ / 湿度 %2%")
            .arg(state.value(QStringLiteral("temperature")).toDouble(), 0, 'f', 1)
            .arg(state.value(QStringLiteral("humidity")).toInt());
    if (devType == QLatin1String("aircon")) {
        if (state.value(QStringLiteral("power")).toInt() == 0)
            return QStringLiteral("关闭");
        return QStringLiteral("%1℃ · %2")
            .arg(state.value(QStringLiteral("target_temp")).toInt())
            .arg(state.value(QStringLiteral("mode")).toString());
    }
    if (devType == QLatin1String("plug")) {
        if (state.value(QStringLiteral("power")).toInt() == 0)
            return QStringLiteral("关闭");
        return QStringLiteral("功率 %1W")
            .arg(state.value(QStringLiteral("watt")).toDouble(), 0, 'f', 0);
    }
    if (devType == QLatin1String("lock"))
        return state.value(QStringLiteral("locked")).toInt() != 0
                   ? QStringLiteral("已上锁 · 电量 %1%")
                         .arg(state.value(QStringLiteral("battery")).toInt())
                   : QStringLiteral("已解锁 · 电量 %1%")
                         .arg(state.value(QStringLiteral("battery")).toInt());
    if (devType == QLatin1String("fan")) {
        if (state.value(QStringLiteral("power")).toInt() == 0)
            return QStringLiteral("关闭");
        return QStringLiteral("风速 %1%").arg(state.value(QStringLiteral("speed")).toInt());
    }
    return QStringLiteral("-");
}

} // namespace sh
