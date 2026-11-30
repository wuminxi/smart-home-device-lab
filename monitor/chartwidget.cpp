#include "monitor/chartwidget.h"

#include <QDateTime>
#include <QPainter>
#include <QVBoxLayout>
#include <QtCharts/QChart>
#include <QtCharts/QChartView>
#include <QtCharts/QDateTimeAxis>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>

ChartWidget::ChartWidget(QWidget* parent) : QWidget(parent)
{
    m_chart = new QChart;
    m_chart->legend()->hide();
    m_chart->setAnimationOptions(QChart::NoAnimation);
    m_chart->setMargins(QMargins(4, 4, 4, 4));

    m_series = new QLineSeries;
    m_series->setName(QStringLiteral("value"));
    m_chart->addSeries(m_series);

    m_axisX = new QDateTimeAxis;
    m_axisX->setFormat(QStringLiteral("HH:mm:ss"));
    m_axisX->setTickCount(5);
    m_chart->addAxis(m_axisX, Qt::AlignBottom);
    m_series->attachAxis(m_axisX);

    m_axisY = new QValueAxis;
    m_axisY->setRange(0, 100);
    m_axisY->setLabelFormat(QStringLiteral("%.0f"));
    m_axisY->setTickCount(6);
    m_chart->addAxis(m_axisY, Qt::AlignLeft);
    m_series->attachAxis(m_axisY);

    m_view = new QChartView(m_chart);
    m_view->setRenderHint(QPainter::Antialiasing);
    m_view->setMinimumHeight(180);

    // 空状态也给出明确标题和时间范围，避免出现 1970-01-01 08:00:00 这类无意义刻度。
    m_chart->setTitle(QStringLiteral("选择设备后显示曲线"));
    m_axisX->setRange(QDateTime::currentDateTime().addSecs(-60), QDateTime::currentDateTime());

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_view);
}

void ChartWidget::resetFor(const QString& deviceId, const QString& devType)
{
    m_deviceId = deviceId;
    m_devType = devType;
    m_series->clear();

    if (devType == QLatin1String("sensor")) {
        m_axisY->setRange(5, 45);
        m_axisY->setLabelFormat(QStringLiteral("%.1f"));
        m_chart->setTitle(QStringLiteral("%1 · 温度 ℃").arg(deviceId));
    } else if (devType == QLatin1String("aircon")) {
        m_axisY->setRange(16, 30);
        m_axisY->setLabelFormat(QStringLiteral("%.0f"));
        m_chart->setTitle(QStringLiteral("%1 · 设定温度 ℃").arg(deviceId));
    } else if (devType == QLatin1String("plug")) {
        m_axisY->setRange(0, 3000);
        m_axisY->setLabelFormat(QStringLiteral("%.0f"));
        m_chart->setTitle(QStringLiteral("%1 · 功率 W").arg(deviceId));
    } else if (devType == QLatin1String("lock")) {
        m_axisY->setRange(0, 100);
        m_axisY->setLabelFormat(QStringLiteral("%.0f"));
        m_chart->setTitle(QStringLiteral("%1 · 电量 %").arg(deviceId));
    } else if (devType == QLatin1String("fan")) {
        m_axisY->setRange(0, 100);
        m_axisY->setLabelFormat(QStringLiteral("%.0f"));
        m_chart->setTitle(QStringLiteral("%1 · 风速 %").arg(deviceId));
    } else if (devType == QLatin1String("curtain")) {
        m_axisY->setRange(0, 100);
        m_axisY->setLabelFormat(QStringLiteral("%.0f"));
        m_chart->setTitle(QStringLiteral("%1 · 开度 %").arg(deviceId));
    } else {
        m_axisY->setRange(0, 100);
        m_axisY->setLabelFormat(QStringLiteral("%.0f"));
        m_chart->setTitle(QStringLiteral("%1 · 亮度 %").arg(deviceId));
    }
    m_axisX->setRange(QDateTime::currentDateTime().addSecs(-60), QDateTime::currentDateTime());
}

void ChartWidget::appendPoint(qint64 ts, double value)
{
    if (m_deviceId.isEmpty())
        return;
    m_series->append(double(ts), value);

    while (m_series->count() > m_maxPoints)
        m_series->remove(0);

    refreshXAxis();
}

void ChartWidget::setPoints(const QVector<QPair<qint64, double>>& points)
{
    m_series->clear();
    for (const auto& p : points)
        m_series->append(double(p.first), p.second);
    while (m_series->count() > m_maxPoints)
        m_series->remove(0);
    refreshXAxis();
}

void ChartWidget::refreshXAxis()
{
    if (m_series->count() == 0)
        return;
    const auto points = m_series->points();
    const qint64 first = qint64(points.first().x());
    const qint64 last = qint64(points.last().x());
    const qint64 min = (last - first < 30000) ? first - 30000 : first;
    m_axisX->setRange(QDateTime::fromMSecsSinceEpoch(min),
                      QDateTime::fromMSecsSinceEpoch(last + 1000));
}
