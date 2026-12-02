#include "common/bannerwidget.h"

#include <QPainter>
#include <QPainterPath>

namespace sh {

BannerWidget::BannerWidget(const QString& resourcePath, int height, QWidget* parent)
    : QWidget(parent), m_pixmap(resourcePath)
{
    setFixedHeight(height);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void BannerWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    if (m_pixmap.isNull())
        return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    QRectF frame = rect().adjusted(0, 0, -1, -1);
    QPainterPath clip;
    clip.addRoundedRect(frame, 10, 10);
    painter.setClipPath(clip);

    // 等比铺满：按「取最大缩放比」算目标尺寸，再居中裁切，避免被压扁
    const QSize target = m_pixmap.size().scaled(size(), Qt::KeepAspectRatioByExpanding);
    const QRect drawRect(QPoint((width() - target.width()) / 2, (height() - target.height()) / 2), target);
    painter.drawPixmap(drawRect, m_pixmap);

    painter.setClipping(false);
    painter.setPen(QColor(0xe6, 0xd5, 0xbd));
    painter.drawRoundedRect(frame, 10, 10);
}

} // namespace sh
