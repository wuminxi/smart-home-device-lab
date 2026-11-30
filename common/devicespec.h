#pragma once

#include <QString>
#include <QVector>

namespace sh {

// 一类设备的参数与能力描述。模拟器用它决定基准值/量程/数据幅度，
// 监控端用它决定滑块范围、下发哪条命令、曲线怎么画。
struct DeviceSpec {
    QString type;         // 协议里的 dev_type
    QString label;        // 中文名
    QString metricKey;    // 上报指标字段名，也决定曲线纵轴
    QString unit;         // 指标单位，空表示无单位
    double base = 50.0;   // 默认基准值
    double min = 0.0;
    double max = 100.0;
    double amplitude = 3.0; // 数据规则扰动幅度
    int decimals = 0;       // 指标小数位
    bool switchable = false;   // 支持 switch 开关
    bool adjustable = false;   // 支持滑块调节
    QString sliderCmd;         // 滑块松开时下发的命令
    QString sliderLabel;       // 滑块旁的说明文字
    bool gatedByPower = false; // 关机后指标归零
};

const QVector<DeviceSpec>& deviceSpecs();
const DeviceSpec* specOf(const QString& devType);

} // namespace sh
