#pragma once

#include <QPixmap>
#include <QWidget>

namespace sh {

// 顶部装饰横幅：把一张横图按「铺满并居中裁切」的方式画在圆角矩形里，
// 窗宽变化时只重算绘制区域，不拉伸变形，也不额外占更多高度。
class BannerWidget : public QWidget
{
public:
    explicit BannerWidget(const QString& resourcePath, int height = 78, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QPixmap m_pixmap;
};

} // namespace sh
