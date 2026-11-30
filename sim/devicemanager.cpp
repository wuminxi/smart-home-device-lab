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
    add(QStringLiteral("light-01"), QStringLiteral("light"), QStringLiteral("客厅主灯"),
        QStringLiteral("客厅"));
    add(QStringLiteral("curtain-01"), QStringLiteral("curtain"), QStringLiteral("客厅窗帘"),
        QStringLiteral("客厅"));
    add(QStringLiteral("sensor-01"), QStringLiteral("sensor"), QStringLiteral("温室传感器"),
        QStringLiteral("温室"));
}
