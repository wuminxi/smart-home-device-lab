#include "common/protocol.h"

#include "common/devicespec.h"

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
    if (const sh::DeviceSpec* spec = specOf(devType))
        return spec->label;
    return QStringLiteral("未知(%1)").arg(devType);
}

QString devTypeMetric(const QString& devType)
{
    if (const sh::DeviceSpec* spec = specOf(devType))
        return spec->metricKey;
    return QStringLiteral("value");
}

namespace {

QString num(const QJsonObject& state, const char* key, int decimals)
{
    return QString::number(state.value(QString::fromUtf8(key)).toDouble(), 'f', decimals);
}

bool isOn(const QJsonObject& state)
{
    return state.value(QStringLiteral("power")).toInt() != 0;
}

const QString kOff = QStringLiteral("关闭");

} // namespace

QString stateSummary(const QString& devType, const QJsonObject& state)
{
    if (devType == QLatin1String("light"))
        return isOn(state) ? QStringLiteral("开 · 亮度 %1%").arg(num(state, "brightness", 0))
                           : kOff;
    if (devType == QLatin1String("curtain"))
        return QStringLiteral("开度 %1%").arg(num(state, "position", 0));
    if (devType == QLatin1String("sensor"))
        return QStringLiteral("%1℃ / 湿度 %2%")
            .arg(num(state, "temperature", 1), num(state, "humidity", 0));
    if (devType == QLatin1String("aircon"))
        return isOn(state) ? QStringLiteral("%1℃ · %2")
                                 .arg(num(state, "target_temp", 0),
                                      state.value(QStringLiteral("mode")).toString())
                           : kOff;
    if (devType == QLatin1String("plug"))
        return isOn(state) ? QStringLiteral("功率 %1W").arg(num(state, "watt", 0)) : kOff;
    if (devType == QLatin1String("lock"))
        return state.value(QStringLiteral("locked")).toInt() != 0
                   ? QStringLiteral("已上锁 · 电量 %1%").arg(num(state, "battery", 0))
                   : QStringLiteral("已解锁 · 电量 %1%").arg(num(state, "battery", 0));
    if (devType == QLatin1String("fan"))
        return isOn(state) ? QStringLiteral("风速 %1%").arg(num(state, "speed", 0)) : kOff;

    if (devType == QLatin1String("tv") || devType == QLatin1String("speaker"))
        return isOn(state) ? QStringLiteral("音量 %1%").arg(num(state, "volume", 0)) : kOff;
    if (devType == QLatin1String("washer") || devType == QLatin1String("dishwasher"))
        return isOn(state) ? QStringLiteral("进度 %1%").arg(num(state, "progress", 0)) : kOff;
    if (devType == QLatin1String("waterdispenser"))
        return isOn(state) ? QStringLiteral("%1℃ 水温").arg(num(state, "temperature", 0)) : kOff;
    if (devType == QLatin1String("heater"))
        return isOn(state) ? QStringLiteral("%1℃ 取暖").arg(num(state, "temperature", 0)) : kOff;
    if (devType == QLatin1String("toilet"))
        return isOn(state) ? QStringLiteral("座温 %1℃").arg(num(state, "seat_temp", 1)) : kOff;
    if (devType == QLatin1String("coffee"))
        return isOn(state) ? QStringLiteral("%1℃ 冲煮").arg(num(state, "temperature", 0)) : kOff;
    if (devType == QLatin1String("airpurifier"))
        return isOn(state)
                   ? QStringLiteral("风速 %1% · PM2.5 %2")
                         .arg(num(state, "speed", 0), num(state, "pm25", 0))
                   : kOff;
    if (devType == QLatin1String("dryingrack"))
        return QStringLiteral("高度 %1%").arg(num(state, "position", 0));
    if (devType == QLatin1String("purifier"))
        return isOn(state) ? QStringLiteral("TDS %1").arg(num(state, "tds", 0)) : kOff;
    if (devType == QLatin1String("projector"))
        return isOn(state) ? QStringLiteral("亮度 %1%").arg(num(state, "brightness", 0)) : kOff;

    return QStringLiteral("-");
}

} // namespace sh
