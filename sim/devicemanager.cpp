#include "sim/devicemanager.h"

DeviceManager::DeviceManager(QObject* parent) : QObject(parent) {}

QStringList DeviceManager::supportedTypes()
{
    return {QStringLiteral("light"),     QStringLiteral("curtain"), QStringLiteral("aircon"),
            QStringLiteral("plug"),      QStringLiteral("fan"),     QStringLiteral("lock"),
            QStringLiteral("sensor")};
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
    // 一套覆盖全部七种类型的示例清单：客厅、主卧、玄关、温室各有设备，
    // 数据规则也刻意错开，监控端一连上就能看到直线/抖动/正弦三种曲线形态。
    struct Seed {
        const char* id;
        const char* type;
        const char* name;
        const char* room;
        SimDevice::Pattern pattern;
    };
    static const Seed seeds[] = {
        {"light-01", "light", "客厅主灯", "客厅", SimDevice::Pattern::Random},
        {"light-02", "light", "主卧床头灯", "主卧", SimDevice::Pattern::Fixed},
        {"curtain-01", "curtain", "客厅窗帘", "客厅", SimDevice::Pattern::Sine},
        {"aircon-01", "aircon", "客厅空调", "客厅", SimDevice::Pattern::Sine},
        {"plug-01", "plug", "客厅插座", "客厅", SimDevice::Pattern::Random},
        {"fan-01", "fan", "主卧风扇", "主卧", SimDevice::Pattern::Sine},
        {"lock-01", "lock", "大门门锁", "玄关", SimDevice::Pattern::Fixed},
        {"sensor-01", "sensor", "温室传感器", "温室", SimDevice::Pattern::Random},
    };
    for (const Seed& s : seeds) {
        if (SimDevice* dev = add(QString::fromUtf8(s.id), QString::fromUtf8(s.type),
                                 QString::fromUtf8(s.name), QString::fromUtf8(s.room)))
            dev->setPattern(s.pattern);
    }
}
