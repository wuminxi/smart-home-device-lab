#include "monitor/devicemodel.h"

#include <QBrush>
#include <QColor>
#include <QDateTime>

DeviceTableModel::DeviceTableModel(QObject* parent) : QAbstractTableModel(parent) {}

int DeviceTableModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int DeviceTableModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 8;
}

QVariant DeviceTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};

    const DeviceRow& row = m_rows.at(index.row());

    if (role == Qt::TextAlignmentRole) {
        if (index.column() == ColOnline || index.column() == ColCount)
            return int(Qt::AlignCenter);
        return {};
    }

    if (role == Qt::ForegroundRole) {
        if (index.column() == ColOnline)
            return QBrush(row.online ? QColor(0x1b, 0x7f, 0x3b) : QColor(0xb0, 0x30, 0x30));
        return {};
    }

    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case ColId: return row.id;
    case ColType: return sh::devTypeName(row.devType);
    case ColName: return row.name;
    case ColRoom: return row.room;
    case ColOnline: return row.online ? QStringLiteral("在线") : QStringLiteral("离线");
    case ColLastTs:
        return row.lastTs > 0
                   ? QDateTime::fromMSecsSinceEpoch(row.lastTs).toString(
                         QStringLiteral("HH:mm:ss"))
                   : QStringLiteral("-");
    case ColValue: return row.valueText;
    case ColCount: return row.reportCount;
    default: return {};
    }
}

QVariant DeviceTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal)
        return {};
    switch (section) {
    case ColId: return QStringLiteral("设备ID");
    case ColType: return QStringLiteral("类型");
    case ColName: return QStringLiteral("名称");
    case ColRoom: return QStringLiteral("房间");
    case ColOnline: return QStringLiteral("状态");
    case ColLastTs: return QStringLiteral("最后上报");
    case ColValue: return QStringLiteral("当前值");
    case ColCount: return QStringLiteral("上报数");
    default: return {};
    }
}

void DeviceTableModel::upsertRegister(const sh::Msg& msg)
{
    const QString devType = msg.payload.value(QStringLiteral("dev_type")).toString();
    const QString name = msg.payload.value(QStringLiteral("name")).toString();
    const QString room = msg.payload.value(QStringLiteral("room")).toString();

    const int existing = rowOf(msg.deviceId);
    if (existing >= 0) {
        DeviceRow& row = m_rows[existing];
        row.devType = devType.isEmpty() ? row.devType : devType;
        row.name = name;
        row.room = room;
        emit dataChanged(index(existing, 0), index(existing, columnCount() - 1));
        return;
    }

    beginInsertRows(QModelIndex(), m_rows.size(), m_rows.size());
    DeviceRow row;
    row.id = msg.deviceId;
    row.devType = devType;
    row.name = name;
    row.room = room;
    row.lastTs = msg.ts;
    m_rows.append(row);
    endInsertRows();
}

void DeviceTableModel::applyTelemetry(const sh::Msg& msg)
{
    const int rowIdx = rowOf(msg.deviceId);
    if (rowIdx < 0) {
        // 没收到注册就先来了遥测：补一行，避免数据丢失。
        upsertRegister(msg);
        return applyTelemetry(msg);
    }

    DeviceRow& row = m_rows[rowIdx];
    row.state = msg.payload;
    row.valueText = formatState(row.devType, msg.payload);
    row.lastTs = msg.ts;
    row.online = true;
    ++row.reportCount;
    emit dataChanged(index(rowIdx, ColOnline), index(rowIdx, columnCount() - 1));
}

void DeviceTableModel::markOnline(const QString& id, qint64 ts)
{
    const int rowIdx = rowOf(id);
    if (rowIdx < 0)
        return;
    DeviceRow& row = m_rows[rowIdx];
    row.lastTs = ts;
    if (!row.online) {
        row.online = true;
        emit dataChanged(index(rowIdx, ColOnline), index(rowIdx, ColLastTs));
    } else {
        emit dataChanged(index(rowIdx, ColLastTs), index(rowIdx, ColLastTs));
    }
}

bool DeviceTableModel::markOffline(const QString& id)
{
    const int rowIdx = rowOf(id);
    if (rowIdx < 0)
        return false;
    DeviceRow& row = m_rows[rowIdx];
    if (!row.online)
        return false;
    row.online = false;
    emit dataChanged(index(rowIdx, ColOnline), index(rowIdx, ColOnline));
    return true;
}

int DeviceTableModel::markAllOffline()
{
    int changed = 0;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].online) {
            m_rows[i].online = false;
            ++changed;
            emit dataChanged(index(i, ColOnline), index(i, ColOnline));
        }
    }
    return changed;
}

void DeviceTableModel::clearAll()
{
    if (m_rows.isEmpty())
        return;
    beginResetModel();
    m_rows.clear();
    endResetModel();
}

int DeviceTableModel::rowOf(const QString& id) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows.at(i).id == id)
            return i;
    }
    return -1;
}

QString DeviceTableModel::idAt(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return {};
    return m_rows.at(row).id;
}

const DeviceRow* DeviceTableModel::rowAt(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return nullptr;
    return &m_rows.at(row);
}

int DeviceTableModel::onlineCount() const
{
    int n = 0;
    for (const DeviceRow& r : m_rows)
        if (r.online)
            ++n;
    return n;
}

QString DeviceTableModel::formatState(const QString& devType, const QJsonObject& state)
{
    if (devType == QLatin1String("light")) {
        if (state.value(QStringLiteral("power")).toInt() == 0)
            return QStringLiteral("关闭");
        return QStringLiteral("开 · 亮度 %1%").arg(state.value(QStringLiteral("brightness")).toInt());
    }
    if (devType == QLatin1String("curtain"))
        return QStringLiteral("开度 %1%").arg(state.value(QStringLiteral("position")).toInt());
    return QStringLiteral("%1℃ / 湿度 %2%")
        .arg(state.value(QStringLiteral("temperature")).toDouble(), 0, 'f', 1)
        .arg(state.value(QStringLiteral("humidity")).toInt());
}
