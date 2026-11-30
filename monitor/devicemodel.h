#pragma once

#include "common/protocol.h"

#include <QAbstractTableModel>
#include <QJsonObject>
#include <QString>
#include <QVector>

struct DeviceRow {
    QString id;
    QString devType;
    QString name;
    QString room;
    bool online = false;
    qint64 lastTs = 0;
    QString valueText;
    int reportCount = 0;
    QJsonObject state;
};

// 监控端的设备列表模型：注册报文建行，遥测报文刷新状态，心跳超时置离线。
// 用 QAbstractTableModel 而不是往 QTableWidget 里塞 item，方便后面接 ProxyModel 过滤。
class DeviceTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { ColId = 0, ColType, ColName, ColRoom, ColOnline, ColLastTs, ColValue, ColCount };

    explicit DeviceTableModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    void upsertRegister(const sh::Msg& msg);
    void applyTelemetry(const sh::Msg& msg);
    void markOnline(const QString& id, qint64 ts);
    bool markOffline(const QString& id);
    int markAllOffline();
    void clearAll();

    int rowOf(const QString& id) const;
    QString idAt(int row) const;
    const DeviceRow* rowAt(int row) const;
    int onlineCount() const;

    static QString formatState(const QString& devType, const QJsonObject& state);

private:
    QVector<DeviceRow> m_rows;
};
