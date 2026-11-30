#include "monitor/eventmodel.h"

#include <QBrush>
#include <QColor>
#include <QDateTime>

EventModel::EventModel(QObject* parent) : QAbstractTableModel(parent) {}

int EventModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int EventModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 5;
}

QVariant EventModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const EventRow& row = m_rows.at(index.row());

    if (role == Qt::ForegroundRole) {
        if (row.level == QLatin1String("ERROR"))
            return QBrush(QColor(0xb0, 0x30, 0x30));
        if (row.level == QLatin1String("WARN"))
            return QBrush(QColor(0xb8, 0x6e, 0x00));
        return {};
    }
    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case ColTime: return QDateTime::fromMSecsSinceEpoch(row.ts).toString(QStringLiteral("HH:mm:ss"));
    case ColDevice: return row.deviceId;
    case ColLevel: return row.level;
    case ColKind: return row.kind;
    case ColDetail: return row.detail;
    default: return {};
    }
}

QVariant EventModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal)
        return {};
    switch (section) {
    case ColTime: return QStringLiteral("时间");
    case ColDevice: return QStringLiteral("设备");
    case ColLevel: return QStringLiteral("级别");
    case ColKind: return QStringLiteral("类型");
    case ColDetail: return QStringLiteral("说明");
    default: return {};
    }
}

void EventModel::addEvent(const QString& deviceId, const QString& level, const QString& kind,
                          const QString& detail, qint64 ts)
{
    // 最多保留 500 条，避免长时间运行越攒越多。
    if (m_rows.size() >= 500) {
        beginRemoveRows(QModelIndex(), 0, 0);
        m_rows.removeFirst();
        endRemoveRows();
    }
    const int newRow = m_rows.size();
    beginInsertRows(QModelIndex(), newRow, newRow);
    EventRow row;
    row.ts = ts > 0 ? ts : QDateTime::currentMSecsSinceEpoch();
    row.deviceId = deviceId;
    row.level = level;
    row.kind = kind;
    row.detail = detail;
    m_rows.append(row);
    endInsertRows();
}

int EventModel::errorCount() const
{
    int n = 0;
    for (const EventRow& r : m_rows)
        if (r.level == QLatin1String("ERROR"))
            ++n;
    return n;
}

void EventModel::clearAll()
{
    if (m_rows.isEmpty())
        return;
    beginResetModel();
    m_rows.clear();
    endResetModel();
}
