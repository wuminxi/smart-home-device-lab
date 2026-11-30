#pragma once

#include <QAbstractTableModel>
#include <QString>
#include <QVector>

struct EventRow {
    qint64 ts = 0;
    QString deviceId;
    QString level; // INFO / WARN / ERROR
    QString kind;  // 离线 / 超时 / NAK / 非法报文 ...
    QString detail;
};

class EventModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column { ColTime = 0, ColDevice, ColLevel, ColKind, ColDetail };

    explicit EventModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    void addEvent(const QString& deviceId, const QString& level, const QString& kind,
                  const QString& detail, qint64 ts = 0);
    int errorCount() const;
    void clearAll();

private:
    QVector<EventRow> m_rows;
};
