#pragma once

#include "common/framer.h"

#include <QHash>
#include <QObject>
#include <QString>

class QTcpServer;
class QTcpSocket;
class SimDevice;
class DeviceManager;

// 设备侧的服务端：客户端连上来之后，SimServer 负责把设备报文广播出去，
// 并把客户端下发的 control 报文路由到对应虚拟设备。
class SimServer : public QObject
{
    Q_OBJECT

public:
    explicit SimServer(DeviceManager* manager, QObject* parent = nullptr);
    ~SimServer() override;

    bool start(quint16 port, QString* error);
    void stop();
    bool isListening() const;
    quint16 port() const { return m_port; }
    int clientCount() const { return m_framers.size(); }

    // 演示“通信中断”：直接把所有客户端踢下线，让监控端走断线/重连流程。
    void kickAllClients();

signals:
    void logMessage(const QString& text);
    void clientCountChanged(int count);
    void listeningChanged(bool listening);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void onDeviceAdded(SimDevice* device);

private:
    void sendRegister(QTcpSocket* socket, SimDevice* device);
    void handleFrame(QTcpSocket* socket, const QByteArray& frame);
    void broadcastFrame(const QByteArray& frame);

    QTcpServer* m_server = nullptr;
    DeviceManager* m_manager = nullptr;
    QHash<QTcpSocket*, sh::LineFramer*> m_framers;
    quint16 m_port = 9527;
    qint64 m_seq = 0;
};
