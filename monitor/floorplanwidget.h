#pragma once

#include <QGraphicsView>
#include <QHash>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

class QGraphicsScene;
class QGraphicsItem;
class DeviceTableModel;
struct DeviceRow;

struct PlanDevice {
    QString id;
    QString name;
    QString room;
    QString devType;
    bool online = false;
    bool on = true;
    QString valueText;
};

// 户型看板：用一张内置的示意户型图，把设备按房间摆进对应的房间格子里，
// 卡片颜色表示开机/关机，圆点表示在线；点卡片弹出设备状态（由外部处理 deviceClicked）。
class FloorPlanWidget : public QGraphicsView
{
    Q_OBJECT

public:
    explicit FloorPlanWidget(QWidget* parent = nullptr);

    void syncFromModel(const DeviceTableModel* model);
    void updateDevice(const DeviceRow& row);
    void setSelectedDevice(const QString& id);
    void refresh();

signals:
    void deviceClicked(const QString& id);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void rebuild(const QVector<PlanDevice>& devices);
    void rebuildRoomLayout(const QVector<PlanDevice>& devices);
    void applyChipState(const PlanDevice& dev);
    void fitAll();

    QGraphicsScene* m_scene = nullptr;
    const DeviceTableModel* m_model = nullptr;
    QHash<QString, QGraphicsItem*> m_chips;
    QString m_selected;
    QStringList m_order;
};
