#pragma once

#include "common/protocol.h"

#include <QJsonObject>
#include <QObject>
#include <QPair>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

// 监控端持久化：设备档案、遥测历史、异常事件、命令执行记录。
// 全部在主线程里访问，避免 QSqlDatabase 跨线程使用的坑。
class DbManager : public QObject
{
    Q_OBJECT

public:
    explicit DbManager(QObject* parent = nullptr);
    ~DbManager() override;

    bool open(QString* error);
    void close();
    bool isOpen() const { return m_db.isOpen(); }
    QString path() const { return m_path; }

    void upsertDevice(const sh::Msg& registerMsg);
    void insertTelemetry(const QString& deviceId, qint64 seq, qint64 ts, double metric,
                         const QJsonObject& payload);
    void insertEvent(const QString& deviceId, qint64 ts, const QString& level,
                     const QString& kind, const QString& detail);
    void insertCommand(const QString& deviceId, qint64 seq, qint64 ts, const QString& command,
                       int code, const QString& result, int rttMs);

    QVector<QPair<qint64, double>> recentTelemetry(const QString& deviceId, int limit) const;
    bool exportCsv(const QString& filePath, QString* error) const;
    qint64 telemetryCount() const;

private:
    bool createTables(QString* error);

    QSqlDatabase m_db;
    QString m_path;
};
