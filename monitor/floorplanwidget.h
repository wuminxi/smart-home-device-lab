#pragma once

#include <QGraphicsView>
#include <QHash>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

class QGraphicsScene;
class QGraphicsItem;
class QGraphicsPixmapItem;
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

// 户型看板：支持两种模式
// 1) 内置模式：按房间拼一张示意户型，设备卡片自动排进各房间；
// 2) 自定义模式：加载用户自己家的户型图（图片），设备卡片可以在图上拖动"标点"，
//    位置按归一化坐标存到本地 JSON，下次打开还在原处。
// 点击卡片弹出设备状态（由外部处理 deviceClicked）。
class FloorPlanWidget : public QGraphicsView
{
    Q_OBJECT

public:
    explicit FloorPlanWidget(QWidget* parent = nullptr);

    void syncFromModel(const DeviceTableModel* model);
    void updateDevice(const DeviceRow& row);
    void setSelectedDevice(const QString& id);

    bool loadBackground(const QString& path);
    void clearBackground();
    void autoArrange();
    bool hasBackground() const { return !m_bgPath.isEmpty(); }
    QString backgroundPath() const { return m_bgPath; }

    // 两种看板：内置示意图 / 用户导入的户型图（图上拖动设备标点）
    void setMode(bool customMode);
    bool isCustomMode() const { return m_customMode; }
    void refresh();

signals:
    void deviceClicked(const QString& id);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void rebuild(const QVector<PlanDevice>& devices);
    void rebuildRoomLayout(const QVector<PlanDevice>& devices);
    void rebuildCustomLayout(const QVector<PlanDevice>& devices);
    void applyChipState(const PlanDevice& dev);
    void fitAll();
    void saveLayout();
    void loadSavedLayout();
    QString layoutFilePath() const;

    QGraphicsScene* m_scene = nullptr;
    const DeviceTableModel* m_model = nullptr;
    QHash<QString, QGraphicsItem*> m_chips;
    QStringList m_order;
    QString m_selected;
    bool m_fitted = false;
    bool m_lastCustom = false;

    QString m_bgPath;
    bool m_customMode = false;
    QGraphicsPixmapItem* m_bgItem = nullptr;
    QHash<QString, QPointF> m_points; // 设备中心点的归一化坐标（0~1）
    bool m_manual = false;           // 用户是否手动拖过位置（否则按网格自动撒点）

    QGraphicsItem* m_dragItem = nullptr;
    QPointF m_dragStartScene;
    QPointF m_dragStartPos;
    bool m_dragMoved = false;
};
