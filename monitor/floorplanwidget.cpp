#include "monitor/floorplanwidget.h"

#include "monitor/devicemodel.h"

#include <QDir>
#include <QFile>
#include <QFontMetrics>
#include <QGraphicsItem>
#include <QGraphicsPixmapItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QResizeEvent>
#include <QShowEvent>
#include <QStandardPaths>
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
    DeviceChip(const PlanDevice& dev, qreal width, qreal height, bool compact)
        : m_dev(dev), m_w(width), m_h(height), m_compact(compact)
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

        QColor fill(QStringLiteral("#ffffff"));
        QColor border(QStringLiteral("#90a4ae"));
        Qt::PenStyle style = Qt::SolidLine;

        if (!m_dev.online) {
            fill = QColor(QStringLiteral("#f1f3f4"));
            border = QColor(QStringLiteral("#bdc1c6"));
            style = Qt::DashLine;
        } else if (m_dev.on) {
            fill = QColor(QStringLiteral("#e8f0fe"));
            border = QColor(QStringLiteral("#1a73e8"));
        }

        QPen pen(border, m_selected ? 2.0 : 1.0, style);
        if (m_selected)
            pen.setColor(QColor(QStringLiteral("#ff7043")));
        painter->setPen(pen);
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(1, 1, m_w - 2, m_h - 2), 8, 8);

        QFont nameFont(QStringLiteral("Microsoft YaHei"), m_compact ? 8 : 9);
        nameFont.setBold(true);
        painter->setFont(nameFont);
        painter->setPen(QColor(m_dev.online ? QStringLiteral("#202124")
                                            : QStringLiteral("#9aa0a6")));
        const QRectF nameRect(7, m_compact ? 0 : 4, m_w - 20, m_compact ? m_h : 18);
        const QString name = QFontMetrics(nameFont).elidedText(m_dev.name, Qt::ElideRight,
                                                               int(nameRect.width()));
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, name);

        if (!m_compact) {
            QFont valueFont(QStringLiteral("Microsoft YaHei"), 8);
            painter->setFont(valueFont);
            painter->setPen(QColor(m_dev.online ? QStringLiteral("#5f6368")
                                                : QStringLiteral("#b0b7bd")));
            const QString value = m_dev.online ? m_dev.valueText : QStringLiteral("离线");
            const QString shown = QFontMetrics(valueFont).elidedText(value, Qt::ElideRight,
                                                                    int(m_w - 24));
            painter->drawText(QRectF(7, m_h - 20, m_w - 24, 16),
                              Qt::AlignLeft | Qt::AlignVCenter, shown);
        }

        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(m_dev.online ? QStringLiteral("#34a853")
                                             : QStringLiteral("#dadce0")));
        painter->drawEllipse(QPointF(m_w - 9, m_compact ? m_h / 2.0 : 11), 3.0, 3.0);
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
    bool m_compact;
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
    setBackgroundBrush(QColor(QStringLiteral("#ffffff")));
    setFrameShape(QFrame::NoFrame);

    loadSavedLayout();
    m_bgItem = nullptr;
    setDragMode(m_customMode ? QGraphicsView::NoDrag : QGraphicsView::ScrollHandDrag);
}

QString FloorPlanWidget::layoutFilePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/floorplan.json");
}

void FloorPlanWidget::loadSavedLayout()
{
    QFile f(layoutFilePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    m_customMode = root.value(QStringLiteral("mode")).toInt() == 1 &&
                   root.value(QStringLiteral("image")).toString().isEmpty() == false;
    const QString image = root.value(QStringLiteral("image")).toString();
    if (!image.isEmpty() && QFile::exists(image))
        m_bgPath = image;

    const QJsonObject points = root.value(QStringLiteral("points")).toObject();
    for (auto it = points.begin(); it != points.end(); ++it) {
        const QJsonArray arr = it.value().toArray();
        if (arr.size() == 2)
            m_points.insert(it.key(), QPointF(arr.at(0).toDouble(), arr.at(1).toDouble()));
    }
    m_manual = root.value(QStringLiteral("manual")).toBool() && !m_points.isEmpty();
}

void FloorPlanWidget::saveLayout()
{
    QJsonObject root;
    root.insert(QStringLiteral("image"), m_bgPath);
    root.insert(QStringLiteral("mode"), m_customMode ? 1 : 0);
    root.insert(QStringLiteral("manual"), m_manual);
    QJsonObject points;
    if (m_manual) {
        for (auto it = m_chips.begin(); it != m_chips.end(); ++it) {
            QRectF rect = m_scene->sceneRect();
            if (rect.width() <= 0 || rect.height() <= 0)
                continue;
            const QRectF chipRect = it.value()->boundingRect();
            const QPointF center = it.value()->pos() + QPointF(chipRect.width() / 2,
                                                              chipRect.height() / 2);
            QJsonArray arr;
            arr.append(center.x() / rect.width());
            arr.append(center.y() / rect.height());
            points.insert(it.key(), arr);
        }
    }
    root.insert(QStringLiteral("points"), points);

    QFile f(layoutFilePath());
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool FloorPlanWidget::loadBackground(const QString& path)
{
    QPixmap pix(path);
    if (pix.isNull())
        return false;

    m_bgPath = path;
    m_customMode = true;
    m_points.clear();
    m_manual = false;
    if (m_model)
        syncFromModel(m_model);
    saveLayout();
    return true;
}

void FloorPlanWidget::clearBackground()
{
    m_bgPath.clear();
    m_points.clear();
    m_manual = false;
    m_customMode = false;
    m_bgItem = nullptr;
    if (m_model)
        syncFromModel(m_model);
    saveLayout();
    setDragMode(QGraphicsView::ScrollHandDrag);
}

void FloorPlanWidget::setMode(bool customMode)
{
    if (m_customMode == customMode)
        return;
    if (customMode && m_bgPath.isEmpty())
        return; // 还没有导入过户型图，保持在示意图
    m_customMode = customMode;
    if (m_model)
        syncFromModel(m_model);
    saveLayout();
}

void FloorPlanWidget::refresh()
{
    if (m_model)
        syncFromModel(m_model);
}

void FloorPlanWidget::autoArrange()
{
    m_points.clear();
    m_manual = false;
    // 强制重建：设备集合没变，光清点表不会触发重排
    m_order.clear();
    if (m_model)
        syncFromModel(m_model);
    saveLayout();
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

    // 设备集合变了（首次注册、断线重连、现场新增），或者切换了看板模式，才重建场景
    const bool customNow = m_customMode && !m_bgPath.isEmpty();
    if (ids != m_order || customNow != m_lastCustom) {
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
        // 这台设备还没画上去（刚注册进来），整张图按模型重建一次
        if (m_model)
            syncFromModel(m_model);
        return;
    }
    applyChipState(dev);
}

void FloorPlanWidget::applyChipState(const PlanDevice& dev)
{
    auto* chip = dynamic_cast<DeviceChip*>(m_chips.value(dev.id, nullptr));
    if (chip)
        chip->setDevice(dev);
}

void FloorPlanWidget::rebuild(const QVector<PlanDevice>& devices)
{
    m_scene->clear();
    m_chips.clear();
    m_dragItem = nullptr;
    m_order.clear();
    for (const PlanDevice& dev : devices)
        m_order.append(dev.id);
    m_order.sort();

    m_bgItem = nullptr;
    m_lastCustom = m_customMode && !m_bgPath.isEmpty();
    if (!m_lastCustom) {
        setDragMode(QGraphicsView::ScrollHandDrag);
        rebuildRoomLayout(devices);
    } else {
        setDragMode(QGraphicsView::NoDrag);
        rebuildCustomLayout(devices);
    }

    if (!m_selected.isEmpty()) {
        auto* chip = dynamic_cast<DeviceChip*>(m_chips.value(m_selected, nullptr));
        if (chip)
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

        auto* roomItem = m_scene->addRect(spec.rect, QPen(QColor(QStringLiteral("#d7dde5")), 1.0),
                                          QBrush(QColor(QStringLiteral("#f8fafc"))));
        roomItem->setZValue(-1);

        QFont roomFont(QStringLiteral("Microsoft YaHei"), 10);
        roomFont.setBold(true);
        auto* label = m_scene->addSimpleText(
            QStringLiteral("%1 · %2 台 / 在线 %3").arg(roomName).arg(list.size()).arg(online),
            roomFont);
        label->setBrush(QColor(QStringLiteral("#4a5568")));
        label->setPos(spec.rect.x() + 10, spec.rect.y() + 6);
        label->setZValue(0);

        const qreal chipW = qMin<qreal>(120.0, spec.rect.width() - 16);
        const qreal chipH = 44.0;
        const qreal gap = 6.0;
        const int cols = qMax(1, int((spec.rect.width() - 16 + gap) / (chipW + gap)));
        for (int i = 0; i < list.size(); ++i) {
            const int col = i % cols;
            const int row = i / cols;
            auto* chip = new DeviceChip(list.at(i), chipW, chipH, false);
            chip->setPos(spec.rect.x() + 8 + col * (chipW + gap),
                         spec.rect.y() + 30 + row * (chipH + gap));
            chip->setZValue(1);
            m_scene->addItem(chip);
            m_chips.insert(list.at(i).id, chip);
        }
    }
}

void FloorPlanWidget::rebuildCustomLayout(const QVector<PlanDevice>& devices)
{
    QPixmap pix(m_bgPath);
    if (pix.isNull()) {
        // 图没了（被移走或路径失效），退回内置户型，避免留一张空白画布
        m_bgPath.clear();
        m_customMode = false;
        rebuildRoomLayout(devices);
        return;
    }

    const QSizeF size = pix.size();
    m_scene->setSceneRect(QRectF(0, 0, size.width(), size.height()));

    m_bgItem = m_scene->addPixmap(pix);
    m_bgItem->setPos(0, 0);
    m_bgItem->setZValue(-1);

    const qreal chipW = 116.0;
    const qreal chipH = 34.0;

    // 用户没手动标过位置时，旧坐标一律作废，重新按网格撒点，避免沿用上一版堆在中心的坐标
    if (!m_manual)
        m_points.clear();

    // 没手动标过点的设备先按网格均匀撒点，用户再拖到准确位置；
    // 手动标过之后，缺位置的（比如新加的设备）也按同一套网格补上。
    // 网格整体内缩半个卡片，避免最外一圈卡片压到户型图边界外面
    const qreal insetX = (chipW / 2 + 16) / qMax<qreal>(1.0, size.width());
    const qreal insetY = (chipH / 2 + 16) / qMax<qreal>(1.0, size.height());
    const int n = qMax(1, devices.size());
    const int cols = int(std::ceil(std::sqrt(double(n))));
    const int rows = int(std::ceil(double(n) / cols));
    for (int i = 0; i < devices.size(); ++i) {
        const PlanDevice& dev = devices.at(i);
        if (m_points.contains(dev.id))
            continue;
        const int col = i % cols;
        const int row = i / cols;
        const qreal fx = (col + 0.5) / cols;
        const qreal fy = (row + 0.5) / rows;
        m_points.insert(dev.id,
                        QPointF(insetX + fx * (1.0 - 2 * insetX),
                                insetY + fy * (1.0 - 2 * insetY)));
    }

    for (const PlanDevice& dev : devices) {
        const QPointF norm = m_points.value(dev.id, QPointF(0.5, 0.5));
        auto* chip = new DeviceChip(dev, chipW, chipH, true);
        chip->setPos(norm.x() * size.width() - chipW / 2,
                     norm.y() * size.height() - chipH / 2);
        chip->setZValue(1);
        m_scene->addItem(chip);
        m_chips.insert(dev.id, chip);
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
        if (m_customMode && !m_bgPath.isEmpty()) {
            // 自定义户型图上：按下先记录起点，松开时再判断是"拖动标点"还是"点开状态"
            m_dragItem = chip;
            m_dragStartScene = mapToScene(event->pos());
            m_dragStartPos = chip->pos();
            m_dragMoved = false;
            event->accept();
            return;
        }
        emit deviceClicked(chip->device().id);
        event->accept();
        return;
    }
    QGraphicsView::mousePressEvent(event);
}

void FloorPlanWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragItem) {
        const QPointF delta = mapToScene(event->pos()) - m_dragStartScene;
        if (std::abs(delta.x()) > 3 || std::abs(delta.y()) > 3)
            m_dragMoved = true;
        const QRectF limit = m_scene->sceneRect();
        const QRectF chipRect = m_dragItem->boundingRect();
        const QPointF target = m_dragStartPos + delta;
        m_dragItem->setPos(qBound(limit.left(), target.x(), limit.right() - chipRect.width()),
                           qBound(limit.top(), target.y(), limit.bottom() - chipRect.height()));
        event->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(event);
}

void FloorPlanWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_dragItem) {
        if (!m_dragMoved) {
            if (auto* chip = dynamic_cast<DeviceChip*>(m_dragItem))
                emit deviceClicked(chip->device().id);
        } else {
            // 拖完立刻落盘，下次打开还是这个位置
            QRectF rect = m_scene->sceneRect();
            const QRectF chipRect = m_dragItem->boundingRect();
            const QPointF center = m_dragItem->pos() + QPointF(chipRect.width() / 2,
                                                              chipRect.height() / 2);
            if (rect.width() > 0 && rect.height() > 0) {
                QString id = QStringLiteral("-");
                if (auto* chip = dynamic_cast<DeviceChip*>(m_dragItem))
                    id = chip->device().id;
                m_points.insert(id, QPointF(center.x() / rect.width(),
                                            center.y() / rect.height()));
                m_manual = true; // 从这一刻起按用户标的位置排
                saveLayout();
            }
        }
        m_dragItem = nullptr;
        event->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(event);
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
    // 留一点边距，避免贴着边框看不清
    QRectF rect = m_scene->sceneRect();
    rect.adjust(-6, -6, 6, 6);
    fitInView(rect, Qt::KeepAspectRatio);
    m_fitted = true;
}
