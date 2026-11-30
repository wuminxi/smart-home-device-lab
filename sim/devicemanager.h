#pragma once

#include "sim/simdevice.h"

#include <QList>
#include <QObject>
#include <QStringList>

// 设备池：负责增删查虚拟设备，并对外发设备进出事件。
class DeviceManager : public QObject
{
    Q_OBJECT

public:
    explicit DeviceManager(QObject* parent = nullptr);

    static QStringList supportedTypes();
    static QString typeLabel(const QString& devType);

    SimDevice* add(const QString& id, const QString& devType, const QString& name,
                   const QString& room);
    bool removeById(const QString& id);
    SimDevice* find(const QString& id) const;
    QList<SimDevice*> devices() const { return m_devices; }
    int count() const { return m_devices.size(); }

    // 造三台示例设备，便于第一次启动就有东西可看。
    void seedDefaults();

signals:
    void deviceAdded(SimDevice* device);
    void deviceRemoved(const QString& id);
    void deviceListChanged();

private:
    QList<SimDevice*> m_devices;
};
