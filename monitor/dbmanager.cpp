#include "monitor/dbmanager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTextStream>

#include <algorithm>

namespace {
const char* kTableSql[] = {
    "CREATE TABLE IF NOT EXISTS device ("
    " device_id TEXT PRIMARY KEY, dev_type TEXT, name TEXT, room TEXT,"
    " last_seen INTEGER DEFAULT 0)",
    "CREATE TABLE IF NOT EXISTS telemetry ("
    " id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT, seq INTEGER,"
    " ts INTEGER, metric REAL, payload TEXT)",
    "CREATE TABLE IF NOT EXISTS event ("
    " id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT, ts INTEGER,"
    " level TEXT, kind TEXT, detail TEXT)",
    "CREATE TABLE IF NOT EXISTS cmd_log ("
    " id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT, seq INTEGER,"
    " ts INTEGER, command TEXT, code INTEGER, result TEXT, rtt_ms INTEGER)",
    "CREATE INDEX IF NOT EXISTS idx_telemetry ON telemetry(device_id, ts)",
    "CREATE INDEX IF NOT EXISTS idx_cmd ON cmd_log(device_id, ts)",
};
} // namespace

DbManager::DbManager(QObject* parent) : QObject(parent) {}

DbManager::~DbManager()
{
    close();
}

bool DbManager::open(QString* error)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    m_path = dir + QStringLiteral("/monitor.db");

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));
    m_db.setDatabaseName(m_path);
    if (!m_db.open()) {
        if (error)
            *error = m_db.lastError().text();
        return false;
    }
    return createTables(error);
}

bool DbManager::createTables(QString* error)
{
    QSqlQuery q(m_db);
    for (const char* sql : kTableSql) {
        if (!q.exec(QString::fromLatin1(sql))) {
            if (error)
                *error = q.lastError().text();
            return false;
        }
    }
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    return true;
}

void DbManager::close()
{
    if (m_db.isOpen())
        m_db.close();
}

void DbManager::upsertDevice(const sh::Msg& registerMsg)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO device(device_id, dev_type, name, room, last_seen) VALUES(?,?,?,?,?) "
        "ON CONFLICT(device_id) DO UPDATE SET dev_type=excluded.dev_type, "
        "name=excluded.name, room=excluded.room, last_seen=excluded.last_seen"));
    q.addBindValue(registerMsg.deviceId);
    q.addBindValue(registerMsg.payload.value(QStringLiteral("dev_type")).toString());
    q.addBindValue(registerMsg.payload.value(QStringLiteral("name")).toString());
    q.addBindValue(registerMsg.payload.value(QStringLiteral("room")).toString());
    q.addBindValue(registerMsg.ts);
    if (!q.exec())
        qWarning() << "upsertDevice failed:" << q.lastError().text();
}

void DbManager::insertTelemetry(const QString& deviceId, qint64 seq, qint64 ts, double metric,
                                const QJsonObject& payload)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO telemetry(device_id, seq, ts, metric, payload) VALUES(?,?,?,?,?)"));
    q.addBindValue(deviceId);
    q.addBindValue(seq);
    q.addBindValue(ts);
    q.addBindValue(metric);
    q.addBindValue(QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)));
    if (!q.exec())
        qWarning() << "insertTelemetry failed:" << q.lastError().text();
}

void DbManager::insertEvent(const QString& deviceId, qint64 ts, const QString& level,
                            const QString& kind, const QString& detail)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO event(device_id, ts, level, kind, detail) VALUES(?,?,?,?,?)"));
    q.addBindValue(deviceId);
    q.addBindValue(ts);
    q.addBindValue(level);
    q.addBindValue(kind);
    q.addBindValue(detail);
    if (!q.exec())
        qWarning() << "insertEvent failed:" << q.lastError().text();
}

void DbManager::insertCommand(const QString& deviceId, qint64 seq, qint64 ts,
                              const QString& command, int code, const QString& result,
                              int rttMs)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO cmd_log(device_id, seq, ts, command, code, result, rtt_ms) "
        "VALUES(?,?,?,?,?,?,?)"));
    q.addBindValue(deviceId);
    q.addBindValue(seq);
    q.addBindValue(ts);
    q.addBindValue(command);
    q.addBindValue(code);
    q.addBindValue(result);
    q.addBindValue(rttMs);
    if (!q.exec())
        qWarning() << "insertCommand failed:" << q.lastError().text();
}

QVector<QPair<qint64, double>> DbManager::recentTelemetry(const QString& deviceId,
                                                          int limit) const
{
    QVector<QPair<qint64, double>> points;
    if (!m_db.isOpen())
        return points;

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT ts, metric FROM telemetry WHERE device_id=? ORDER BY ts DESC LIMIT ?"));
    q.addBindValue(deviceId);
    q.addBindValue(limit);
    if (!q.exec())
        return points;

    while (q.next())
        points.append({q.value(0).toLongLong(), q.value(1).toDouble()});
    std::reverse(points.begin(), points.end());
    return points;
}

bool DbManager::exportCsv(const QString& filePath, QString* error) const
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error)
            *error = file.errorString();
        return false;
    }

    QTextStream out(&file);
    out << "device_id,seq,time,metric,payload\n";

    QSqlQuery q(m_db);
    if (!q.exec(QStringLiteral(
            "SELECT device_id, seq, ts, metric, payload FROM telemetry ORDER BY ts"))) {
        if (error)
            *error = q.lastError().text();
        return false;
    }
    while (q.next()) {
        const qint64 ts = q.value(2).toLongLong();
        const QString time = QDateTime::fromMSecsSinceEpoch(ts).toString(
            QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
        QString payload = q.value(4).toString();
        payload.replace(QLatin1Char('"'), QLatin1String("\"\""));
        out << q.value(0).toString() << ',' << q.value(1).toInt() << ',' << time << ','
            << q.value(3).toDouble() << ",\"" << payload << "\"\n";
    }
    return true;
}

qint64 DbManager::telemetryCount() const
{
    if (!m_db.isOpen())
        return 0;
    QSqlQuery q(m_db);
    if (!q.exec(QStringLiteral("SELECT COUNT(*) FROM telemetry")) || !q.next())
        return 0;
    return q.value(0).toLongLong();
}
