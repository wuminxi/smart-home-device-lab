#include "sim/devicemanager.h"

#include "common/devicespec.h"

DeviceManager::DeviceManager(QObject* parent) : QObject(parent) {}

QStringList DeviceManager::supportedTypes()
{
    QStringList types;
    for (const sh::DeviceSpec& spec : sh::deviceSpecs())
        types << spec.type;
    return types;
}

QString DeviceManager::typeLabel(const QString& devType)
{
    return sh::devTypeName(devType);
}

SimDevice* DeviceManager::add(const QString& id, const QString& devType, const QString& name,
                              const QString& room)
{
    if (id.isEmpty() || find(id))
        return nullptr;

    auto* dev = new SimDevice(id, devType, name, room, this);
    m_devices.append(dev);
    emit deviceAdded(dev);
    emit deviceListChanged();
    return dev;
}

bool DeviceManager::removeById(const QString& id)
{
    for (int i = 0; i < m_devices.size(); ++i) {
        if (m_devices.at(i)->deviceId() == id) {
            SimDevice* dev = m_devices.takeAt(i);
            dev->setOnline(false);
            dev->deleteLater();
            emit deviceRemoved(id);
            emit deviceListChanged();
            return true;
        }
    }
    return false;
}

SimDevice* DeviceManager::find(const QString& id) const
{
    for (SimDevice* dev : m_devices) {
        if (dev->deviceId() == id)
            return dev;
    }
    return nullptr;
}

void DeviceManager::seedDefaults()
{
    // 按真实户型铺设备：四室两厅两卫一厨一阳台（主卧、次卧一、次卧二、书房），19 类设备共 37 台。
    // 数量按实际来（窗帘 4、空调 2、插座 6），上报周期也分档：插座/门锁/传感器 5 秒，其余 3 秒，
    // 免得几十台设备同时上报把日志刷爆。
    struct Seed {
        const char* id;
        const char* type;
        const char* name;
        const char* room;
        SimDevice::Pattern pattern;
        int intervalSec;
    };
    static const Seed seeds[] = {
        {"light-01", "light", "客厅主灯", "客厅", SimDevice::Pattern::Random, 3},
        {"light-02", "light", "餐厅吊灯", "餐厅", SimDevice::Pattern::Fixed, 3},
        {"curtain-01", "curtain", "客厅窗帘", "客厅", SimDevice::Pattern::Sine, 3},
        {"aircon-01", "aircon", "客厅空调", "客厅", SimDevice::Pattern::Sine, 3},
        {"plug-01", "plug", "电视柜插座", "客厅", SimDevice::Pattern::Random, 5},
        {"plug-02", "plug", "餐厅插座", "餐厅", SimDevice::Pattern::Random, 5},
        {"tv-01", "tv", "客厅电视", "客厅", SimDevice::Pattern::Fixed, 3},
        {"speaker-01", "speaker", "客厅音响", "客厅", SimDevice::Pattern::Sine, 3},
        {"projector-01", "projector", "客厅投影仪", "客厅", SimDevice::Pattern::Fixed, 3},
        {"airpur-01", "airpurifier", "客厅净化器", "客厅", SimDevice::Pattern::Sine, 3},

        {"light-03", "light", "主卧床头灯", "主卧", SimDevice::Pattern::Random, 3},
        {"curtain-02", "curtain", "主卧窗帘", "主卧", SimDevice::Pattern::Sine, 3},
        {"aircon-02", "aircon", "主卧空调", "主卧", SimDevice::Pattern::Sine, 3},
        {"plug-03", "plug", "床头插座", "主卧", SimDevice::Pattern::Random, 5},
        {"fan-01", "fan", "主卧风扇", "主卧", SimDevice::Pattern::Sine, 3},
        {"sensor-02", "sensor", "主卧温湿度", "主卧", SimDevice::Pattern::Random, 5},

        {"light-04", "light", "次卧吸顶灯", "次卧", SimDevice::Pattern::Fixed, 3},
        {"curtain-03", "curtain", "次卧窗帘", "次卧", SimDevice::Pattern::Sine, 3},
        {"plug-04", "plug", "次卧插座", "次卧", SimDevice::Pattern::Random, 5},
        {"lock-02", "lock", "次卧门锁", "次卧", SimDevice::Pattern::Fixed, 5},

        {"light-05", "light", "书房台灯", "书房", SimDevice::Pattern::Random, 3},
        {"curtain-04", "curtain", "书房窗帘", "书房", SimDevice::Pattern::Sine, 3},
        {"plug-05", "plug", "书桌插座", "书房", SimDevice::Pattern::Random, 5},

        {"light-07", "light", "次卧二吸顶灯", "次卧二", SimDevice::Pattern::Fixed, 3},
        {"plug-07", "plug", "次卧二插座", "次卧二", SimDevice::Pattern::Random, 5},

        {"light-06", "light", "阳台灯", "阳台", SimDevice::Pattern::Fixed, 3},
        {"sensor-01", "sensor", "阳台温湿度", "阳台", SimDevice::Pattern::Sine, 5},
        {"dryingrack-01", "dryingrack", "电动晾衣架", "阳台", SimDevice::Pattern::Sine, 3},
        {"washer-01", "washer", "洗衣机", "阳台", SimDevice::Pattern::Rising, 4},
        {"plug-06", "plug", "阳台插座", "阳台", SimDevice::Pattern::Random, 5},

        {"heater-01", "heater", "主卫浴霸", "主卫", SimDevice::Pattern::Sine, 3},
        {"toilet-01", "toilet", "智能马桶", "主卫", SimDevice::Pattern::Fixed, 3},

        {"purifier-01", "purifier", "厨房净水器", "厨房", SimDevice::Pattern::Random, 5},
        {"dishwasher-01", "dishwasher", "洗碗机", "厨房", SimDevice::Pattern::Rising, 4},
        {"water-01", "waterdispenser", "饮水机", "厨房", SimDevice::Pattern::Fixed, 3},
        {"coffee-01", "coffee", "咖啡机", "厨房", SimDevice::Pattern::Sine, 3},

        {"lock-01", "lock", "大门门锁", "玄关", SimDevice::Pattern::Fixed, 5},
    };
    for (const Seed& s : seeds) {
        if (SimDevice* dev = add(QString::fromUtf8(s.id), QString::fromUtf8(s.type),
                                 QString::fromUtf8(s.name), QString::fromUtf8(s.room))) {
            dev->setPattern(s.pattern);
            dev->setIntervalSec(s.intervalSec);
        }
    }
}
