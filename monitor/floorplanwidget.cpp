#include "monitor/floorplanwidget.h"

#include "monitor/devicemodel.h"

#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QJsonObject>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QResizeEvent>
#include <QShowEvent>
#include <algorithm>
#include <cmath>

namespace {

struct RoomSpec {
    const char* name;
    QRectF rect;
};

// 内置示意户型：上排客厅/餐厅/厨房/玄关，中间主卧与主卫，下排阳台与三个房间。
const RoomSpec kRooms[] = {
    {"客厅", QRectF(32, 32, 320, 270)},
    {"餐厅", QRectF(364, 32, 210, 160)},
    {"厨房", QRectF(586, 32, 262, 152)},
    {"玄关", QRectF(856, 32, 156, 160)},
    {"主卧", QRectF(364, 248, 290, 200)},
    {"主卫", QRectF(666, 260, 140, 150)},
    {"阳台", QRectF(32, 302, 320, 180)},
    {"次卧", QRectF(32, 492, 250, 246)},
    {"次卧二", QRectF(294, 492, 250, 246)},
    {"书房", QRectF(556, 492, 250, 246)},
    {"其他", QRectF(840, 240, 170, 300)},
};

// 设备卡片：底色表示开关状态，边框表示选中，右上角圆点表示在线。
class DeviceChip : public QGraphicsItem
{
public:
    DeviceChip(const PlanDevice& dev, qreal width, qreal height)
        : m_dev(dev), m_w(width), m_h(height)
    {
        setAcceptHoverEvents(true);
        refreshToolTip();
    }

    const PlanDevice& device() const { return m_dev; }

    void setDevice(const PlanDevice& dev)
    {
        m_dev = dev;
        refreshToolTip();
        update();
    }

    void setSelected(bool on)
    {
        if (m_selected == on)
            return;
        m_selected = on;
        update();
    }

    QRectF boundingRect() const override { return QRectF(0, 0, m_w, m_h); }

    void paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*) override
    {
        painter->setRenderHint(QPainter::Antialiasing, true);

        QColor fill(QStringLiteral("#fffdf8"));
        QColor border(QStringLiteral("#ddcdb6"));
        Qt::PenStyle style = Qt::SolidLine;

        if (!m_dev.online) {
            fill = QColor(QStringLiteral("#f3ede4"));
            border = QColor(QStringLiteral("#cfc3b2"));
            style = Qt::DashLine;
        } else if (m_dev.on) {
            fill = QColor(QStringLiteral("#fff1de"));
            border = QColor(QStringLiteral("#d98e4a"));
        }

        QPen pen(border, m_selected ? 2.0 : 1.0, style);
        if (m_selected)
            pen.setColor(QColor(QStringLiteral("#c25b3a")));
        painter->setPen(pen);
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(1, 1, m_w - 2, m_h - 2), 8, 8);

        QFont nameFont(QStringLiteral("Microsoft YaHei"), 9);
        nameFont.setBold(true);
        painter->setFont(nameFont);
        painter->setPen(QColor(m_dev.online ? QStringLiteral("#4a3728")
                                            : QStringLiteral("#a89b8c")));
        const QString name = QFontMetrics(nameFont).elidedText(m_dev.name, Qt::ElideRight,
                                                               int(m_w - 20));
        painter->drawText(QRectF(7, 4, m_w - 20, 18), Qt::AlignLeft | Qt::AlignVCenter, name);

        QFont valueFont(QStringLiteral("Microsoft YaHei"), 8);
        painter->setFont(valueFont);
        painter->setPen(QColor(m_dev.online ? QStringLiteral("#7a6350")
                                            : QStringLiteral("#b6aa9b")));
        const QString value = m_dev.online ? m_dev.valueText : QStringLiteral("离线");
        const QString shown = QFontMetrics(valueFont).elidedText(value, Qt::ElideRight,
                                                                int(m_w - 24));
        painter->drawText(QRectF(7, m_h - 20, m_w - 24, 16),
                          Qt::AlignLeft | Qt::AlignVCenter, shown);

        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(m_dev.online ? QStringLiteral("#7fb08a")
                                             : QStringLiteral("#ded2c2")));
        painter->drawEllipse(QPointF(m_w - 9, 11), 3.0, 3.0);
    }

private:
    void refreshToolTip()
    {
        setToolTip(QStringLiteral("%1（%2）\n%3\n当前：%4")
                       .arg(m_dev.name, m_dev.id, m_dev.room,
                            m_dev.online ? m_dev.valueText : QStringLiteral("离线")));
    }

    PlanDevice m_dev;
    qreal m_w;
    qreal m_h;
    bool m_selected = false;
};

bool deviceIsOn(const QJsonObject& state)
{
    // 有 power 字段就看开关；窗帘、传感器、门锁这类没有统一开关量，按"在线即亮"画
    if (state.contains(QStringLiteral("power")))
        return state.value(QStringLiteral("power")).toInt() != 0;
    return true;
}

} // namespace

FloorPlanWidget::FloorPlanWidget(QWidget* parent)
    : QGraphicsView(parent)
{
    m_scene = new QGraphicsScene(this);
    m_scene->setSceneRect(0, 0, 1040, 760);
    setScene(m_scene);
    setRenderHint(QPainter::Antialiasing, true);
    setRenderHint(QPainter::TextAntialiasing, true);
    // 用暖色纸纹铺底，和整台程序的米白主题一致；资源缺失就退回纯色
    const QPixmap texture(QStringLiteral(":/ui/paper.jpg"));
    if (texture.isNull())
        setBackgroundBrush(QColor(QStringLiteral("#fbf7f1")));
    else
        setBackgroundBrush(QBrush(texture));
    setFrameShape(QFrame::NoFrame);
    setDragMode(QGraphicsView::ScrollHandDrag);
}

void FloorPlanWidget::syncFromModel(const DeviceTableModel* model)
{
    m_model = model;
    QVector<PlanDevice> devices;
    QStringList ids;
    for (int row = 0; row < model->rowCount(); ++row) {
        const DeviceRow* r = model->rowAt(row);
        if (!r)
            continue;
        PlanDevice dev;
        dev.id = r->id;
        dev.name = r->name;
        dev.room = r->room;
        dev.devType = r->devType;
        dev.online = r->online;
        dev.on = deviceIsOn(r->state);
        dev.valueText = r->valueText;
        devices.append(dev);
        ids.append(dev.id);
    }
    ids.sort();

    // 设备集合变了（首次注册、断线重连、现场新增）才重建场景，否则只刷新卡片状态
    if (ids != m_order) {
        rebuild(devices);
        return;
    }
    for (const PlanDevice& dev : devices)
        applyChipState(dev);
}

void FloorPlanWidget::updateDevice(const DeviceRow& row)
{
    PlanDevice dev;
    dev.id = row.id;
    dev.name = row.name;
    dev.room = row.room;
    dev.devType = row.devType;
    dev.online = row.online;
    dev.on = deviceIsOn(row.state);
    dev.valueText = row.valueText;

    if (!m_chips.contains(dev.id)) {
        if (m_model)
            syncFromModel(m_model);
        return;
    }
    applyChipState(dev);
}

void FloorPlanWidget::applyChipState(const PlanDevice& dev)
{
    if (auto* chip = dynamic_cast<DeviceChip*>(m_chips.value(dev.id, nullptr)))
        chip->setDevice(dev);
}

void FloorPlanWidget::rebuild(const QVector<PlanDevice>& devices)
{
    m_scene->clear();
    m_chips.clear();
    m_order.clear();
    for (const PlanDevice& dev : devices)
        m_order.append(dev.id);
    m_order.sort();

    rebuildRoomLayout(devices);

    if (!m_selected.isEmpty()) {
        if (auto* chip = dynamic_cast<DeviceChip*>(m_chips.value(m_selected, nullptr)))
            chip->setSelected(true);
    }
    fitAll();
}

void FloorPlanWidget::rebuildRoomLayout(const QVector<PlanDevice>& devices)
{
    m_scene->setSceneRect(0, 0, 1040, 760);

    QHash<QString, QVector<PlanDevice>> byRoom;
    for (const PlanDevice& dev : devices) {
        QString room = dev.room.isEmpty() ? QStringLiteral("其他") : dev.room;
        bool known = false;
        for (const RoomSpec& spec : kRooms) {
            if (room == QString::fromUtf8(spec.name)) {
                known = true;
                break;
            }
        }
        if (!known)
            room = QStringLiteral("其他");
        byRoom[room].append(dev);
    }

    for (const RoomSpec& spec : kRooms) {
        const QString roomName = QString::fromUtf8(spec.name);
        auto it = byRoom.find(roomName);
        if (it == byRoom.end() || it->isEmpty())
            continue;
        QVector<PlanDevice>& list = *it;
        std::sort(list.begin(), list.end(),
                  [](const PlanDevice& a, const PlanDevice& b) { return a.id < b.id; });

        int online = 0;
        for (const PlanDevice& d : list) {
            if (d.online)
                ++online;
        }

        auto* roomItem = m_scene->addRect(spec.rect, QPen(QColor(QStringLiteral("#ecdcc6")), 1.0),
                                          QBrush(QColor(QStringLiteral("#fffaf2"))));
        roomItem->setZValue(-1);

        QFont roomFont(QStringLiteral("Microsoft YaHei"), 10);
        roomFont.setBold(true);
        auto* label = m_scene->addSimpleText(
            QStringLiteral("%1 · %2 台 / 在线 %3").arg(roomName).arg(list.size()).arg(online),
            roomFont);
        label->setBrush(QColor(QStringLiteral("#8a6f56")));
        label->setPos(spec.rect.x() + 10, spec.rect.y() + 6);
        label->setZValue(0);

        const qreal chipW = qMin<qreal>(120.0, spec.rect.width() - 16);
        const qreal chipH = 44.0;
        const qreal gap = 6.0;
        const int cols = qMax(1, int((spec.rect.width() - 16 + gap) / (chipW + gap)));
        for (int i = 0; i < list.size(); ++i) {
            const int col = i % cols;
            const int row = i / cols;
            auto* chip = new DeviceChip(list.at(i), chipW, chipH);
            chip->setPos(spec.rect.x() + 8 + col * (chipW + gap),
                         spec.rect.y() + 30 + row * (chipH + gap));
            chip->setZValue(1);
            m_scene->addItem(chip);
            m_chips.insert(list.at(i).id, chip);
        }
    }
}

void FloorPlanWidget::setSelectedDevice(const QString& id)
{
    if (m_selected == id)
        return;
    if (auto* oldChip = dynamic_cast<DeviceChip*>(m_chips.value(m_selected, nullptr)))
        oldChip->setSelected(false);
    m_selected = id;
    if (auto* chip = dynamic_cast<DeviceChip*>(m_chips.value(m_selected, nullptr))) {
        chip->setSelected(true);
        ensureVisible(chip, 40, 40);
    }
}

void FloorPlanWidget::mousePressEvent(QMouseEvent* event)
{
    if (auto* chip = dynamic_cast<DeviceChip*>(itemAt(event->pos()))) {
        emit deviceClicked(chip->device().id);
        event->accept();
        return;
    }
    QGraphicsView::mousePressEvent(event);
}

void FloorPlanWidget::refresh()
{
    if (m_model)
        syncFromModel(m_model);
}

void FloorPlanWidget::resizeEvent(QResizeEvent* event)
{
    QGraphicsView::resizeEvent(event);
    fitAll();
}

void FloorPlanWidget::showEvent(QShowEvent* event)
{
    QGraphicsView::showEvent(event);
    fitAll();
}

void FloorPlanWidget::fitAll()
{
    if (m_scene->items().isEmpty())
        return;
    QRectF rect = m_scene->sceneRect();
    rect.adjust(-6, -6, 6, 6);
    fitInView(rect, Qt::KeepAspectRatio);
}
