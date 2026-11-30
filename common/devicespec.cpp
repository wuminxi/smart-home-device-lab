#include "common/devicespec.h"

namespace sh {

namespace {

DeviceSpec make(const char* type, const char* label, const char* metric, const char* unit,
                double base, double min, double max, double amp, int decimals)
{
    DeviceSpec s;
    s.type = QString::fromUtf8(type);
    s.label = QString::fromUtf8(label);
    s.metricKey = QString::fromUtf8(metric);
    s.unit = QString::fromUtf8(unit);
    s.base = base;
    s.min = min;
    s.max = max;
    s.amplitude = amp;
    s.decimals = decimals;
    return s;
}

DeviceSpec withSlider(DeviceSpec s, const char* cmd, const char* label)
{
    s.adjustable = true;
    s.sliderCmd = QString::fromUtf8(cmd);
    s.sliderLabel = QString::fromUtf8(label);
    return s;
}

} // namespace

const QVector<DeviceSpec>& deviceSpecs()
{
    static const QVector<DeviceSpec> specs = [] {
        QVector<DeviceSpec> v;

        DeviceSpec light = make("light", "灯具", "brightness", "%", 60, 0, 100, 3, 0);
        light.switchable = true;
        light.gatedByPower = true;
        v << withSlider(light, "set_brightness", "亮度");

        v << withSlider(make("curtain", "窗帘", "position", "%", 40, 0, 100, 3, 0),
                        "set_position", "开度");

        DeviceSpec aircon = make("aircon", "空调", "target_temp", "℃", 26, 16, 30, 0.8, 0);
        aircon.switchable = true;
        v << withSlider(aircon, "set_temperature", "设定温度");

        DeviceSpec plug = make("plug", "插座", "watt", "W", 800, 0, 3000, 120, 0);
        plug.switchable = true;
        plug.gatedByPower = true;
        v << plug;

        DeviceSpec fan = make("fan", "风扇", "speed", "%", 50, 0, 100, 8, 0);
        fan.switchable = true;
        fan.gatedByPower = true;
        v << withSlider(fan, "set_speed", "风速");

        v << make("lock", "门锁", "battery", "%", 85, 0, 100, 1.5, 0);

        v << make("sensor", "传感器", "temperature", "℃", 24.5, 5, 45, 1.2, 1);

        DeviceSpec tv = make("tv", "电视机", "volume", "%", 45, 0, 100, 4, 0);
        tv.switchable = true;
        tv.gatedByPower = true;
        v << withSlider(tv, "set_volume", "音量");

        DeviceSpec speaker = make("speaker", "音响", "volume", "%", 60, 0, 100, 5, 0);
        speaker.switchable = true;
        speaker.gatedByPower = true;
        v << withSlider(speaker, "set_volume", "音量");

        DeviceSpec washer = make("washer", "洗衣机", "progress", "%", 40, 0, 100, 6, 0);
        washer.switchable = true;
        v << withSlider(washer, "set_progress", "洗衣进度");

        DeviceSpec water = make("waterdispenser", "饮水机", "temperature", "℃", 85, 40, 100, 2, 0);
        water.switchable = true;
        v << withSlider(water, "set_temperature", "水温");

        DeviceSpec airpur = make("airpurifier", "空气净化器", "speed", "%", 60, 0, 100, 7, 0);
        airpur.switchable = true;
        airpur.gatedByPower = true;
        v << withSlider(airpur, "set_speed", "风速");

        DeviceSpec heater = make("heater", "浴霸", "temperature", "℃", 32, 25, 45, 1.5, 0);
        heater.switchable = true;
        v << withSlider(heater, "set_temperature", "取暖温度");

        DeviceSpec toilet = make("toilet", "智能马桶", "seat_temp", "℃", 35, 30, 40, 0.6, 1);
        toilet.switchable = true;
        v << withSlider(toilet, "set_temperature", "座圈温度");

        DeviceSpec coffee = make("coffee", "咖啡机", "temperature", "℃", 92, 80, 96, 1.2, 0);
        coffee.switchable = true;
        v << withSlider(coffee, "set_temperature", "冲煮水温");

        DeviceSpec dish = make("dishwasher", "洗碗机", "progress", "%", 30, 0, 100, 5, 0);
        dish.switchable = true;
        v << withSlider(dish, "set_progress", "洗涤进度");

        v << withSlider(make("dryingrack", "电动晾衣架", "position", "%", 60, 0, 100, 4, 0),
                        "set_position", "升降高度");

        DeviceSpec purifier = make("purifier", "净水器", "tds", "", 60, 0, 500, 20, 0);
        purifier.switchable = true;
        v << purifier;

        DeviceSpec projector = make("projector", "投影仪", "brightness", "%", 55, 0, 100, 5, 0);
        projector.switchable = true;
        projector.gatedByPower = true;
        v << withSlider(projector, "set_brightness", "画面亮度");

        return v;
    }();
    return specs;
}

const DeviceSpec* specOf(const QString& devType)
{
    for (const DeviceSpec& s : deviceSpecs()) {
        if (s.type == devType)
            return &s;
    }
    return nullptr;
}

} // namespace sh
