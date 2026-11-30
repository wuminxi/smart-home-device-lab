#pragma once

#include <QString>
#include <QJsonObject>
#include <QByteArray>

namespace sh {

enum class MsgType {
    Unknown,
    Register,
    Telemetry,
    Heartbeat,
    Control,
    Ack,
    Error
};

enum class ErrCode {
    Ok = 0,
    InvalidField = 1,
    DeviceBusy = 2,
    Unsupported = 3,
    Internal = 4,
    Timeout = 5,
    NotFound = 6
};

struct Msg {
    MsgType type = MsgType::Unknown;
    QString typeText;
    QString deviceId;
    qint64 seq = 0;
    qint64 ts = 0;
    QJsonObject payload;
};

QString typeToString(MsgType t);
MsgType typeFromString(const QString& text);
QString errText(int code);

Msg makeMsg(MsgType type, const QString& deviceId, qint64 seq, qint64 ts,
            const QJsonObject& payload);

Msg makeRegister(const QString& id, const QString& devType, const QString& name,
                 const QString& room, qint64 seq, qint64 ts);

Msg makeTelemetry(const QString& id, qint64 seq, qint64 ts, const QJsonObject& state);

Msg makeHeartbeat(const QString& id, qint64 seq, qint64 ts, qint64 uptimeMs);

Msg makeControl(const QString& id, qint64 seq, qint64 ts, const QString& command,
                const QJsonObject& params);

Msg makeAck(const QString& id, qint64 seq, qint64 ts, int code, const QString& message,
            const QJsonObject& state);

Msg makeError(const QString& id, qint64 seq, qint64 ts, int code, const QString& detail);

QByteArray toFrame(const Msg& msg);

bool parseFrame(const QByteArray& frame, Msg* out, QString* error);

QString devTypeName(const QString& devType);
QString devTypeMetric(const QString& devType);
// 把状态 JSON 压成一行中文摘要，模拟器表格与监控端列表共用同一套口径。
QString stateSummary(const QString& devType, const QJsonObject& state);

} // namespace sh
