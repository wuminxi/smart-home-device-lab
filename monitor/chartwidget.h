#pragma once

#include <QPair>
#include <QVector>
#include <QWidget>

class QChart;
class QChartView;
class QLineSeries;
class QDateTimeAxis;
class QValueAxis;

// 用 Qt Charts 画设备指标曲线。切换设备时先清空再按类型重设 Y 轴范围。
class ChartWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ChartWidget(QWidget* parent = nullptr);

    void resetFor(const QString& deviceId, const QString& devType);
    void appendPoint(qint64 ts, double value);
    void setPoints(const QVector<QPair<qint64, double>>& points);
    QString deviceId() const { return m_deviceId; }

private:
    void refreshXAxis();

    QChart* m_chart = nullptr;
    QChartView* m_view = nullptr;
    QLineSeries* m_series = nullptr;
    QDateTimeAxis* m_axisX = nullptr;
    QValueAxis* m_axisY = nullptr;
    QString m_deviceId;
    QString m_devType;
    int m_maxPoints = 120;
};
