#include "sim/simserver.h"

#include "sim/devicemanager.h"
#include "sim/simdevice.h"

#include <QDateTime>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

SimServer::SimServer(DeviceManager* manager, QObject* parent)
    : QObject(parent), m_manager(manager)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &SimServer::onNewConnection);
    if (m_manager) {
        connect(m_manager, &DeviceManager::deviceAdded, this, &SimServer::onDeviceAdded);
    }
}

SimServer::~SimServer()
{
    stop();
}

bool SimServer::start(quint16 port, QString* error)
{
    if (m_server->isListening())
        return true;

    if (!m_server->listen(QHostAddress::Any, port)) {
        if (error)
            *error = m_server->errorString();
        return false;
    }
    m_port = port;
    qInfo() << "SimServer listening on" << port;

    // 服务端启动前就存在的设备也要接上广播链路。
    if (m_manager) {
        for (SimDevice* dev : m_manager->devices()) {
            connect(dev, &SimDevice::frameReady, this, &SimServer::broadcastFrame,
                    Qt::UniqueConnection);
        }
    }

    emit logMessage(QStringLiteral("● 服务端已启动，监听端口 %1").arg(port));
    emit listeningChanged(true);
    return true;
}

void SimServer::stop()
{
    for (auto it = m_framers.begin(); it != m_framers.end(); ++it) {
        it.key()->disconnectFromHost();
        delete it.value();
    }
    m_framers.clear();
    if (m_server->isListening()) {
        m_server->close();
        emit logMessage(QStringLiteral("○ 服务端已停止监听"));
        emit listeningChanged(false);
    }
    emit clientCountChanged(0);
}

bool SimServer::isListening() const
{
    return m_server && m_server->isListening();
}

void SimServer::kickAllClients()
{
    const auto sockets = m_framers.keys();
    for (QTcpSocket* s : sockets) {
        s->disconnectFromHost();
        if (s->state() != QAbstractSocket::UnconnectedState)
            s->abort();
    }
    emit logMessage(QStringLiteral("⚠ 已强制断开全部客户端（模拟通信中断）"));
}

void SimServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket* socket = m_server->nextPendingConnection();
        m_framers.insert(socket, new sh::LineFramer());

        connect(socket, &QTcpSocket::readyRead, this, &SimServer::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &SimServer::onDisconnected);

        emit logMessage(QStringLiteral("● 客户端接入 %1").arg(socket->peerAddress().toString()));
        emit clientCountChanged(clientCount());

        // 新客户端接入后立刻把全部设备的注册信息和当前值推过去。
        for (SimDevice* dev : m_manager->devices()) {
            sendRegister(socket, dev);
            dev->forceReport();
        }
    }
}

void SimServer::sendRegister(QTcpSocket* socket, SimDevice* device)
{
    const sh::Msg msg = sh::makeRegister(device->deviceId(), device->devType(),
                                         device->name(), device->room(), ++m_seq,
                                         QDateTime::currentMSecsSinceEpoch());
    const QByteArray frame = sh::toFrame(msg);
    socket->write(frame);
    emit logMessage(QStringLiteral("↑ 注册 %1").arg(device->deviceId()));
}

void SimServer::onReadyRead()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket)
        return;

    sh::LineFramer* framer = m_framers.value(socket, nullptr);
    if (!framer)
        return;

    framer->append(socket->readAll());
    for (const QByteArray& frame : framer->takeFrames())
        handleFrame(socket, frame);
}

void SimServer::handleFrame(QTcpSocket* socket, const QByteArray& frame)
{
    sh::Msg msg;
    QString error;
    if (!sh::parseFrame(frame, &msg, &error)) {
        emit logMessage(QStringLiteral("✗ 非法报文：%1").arg(error));
        socket->write(sh::toFrame(sh::makeError(QStringLiteral("unknown"), 0,
                                                QDateTime::currentMSecsSinceEpoch(),
                                                int(sh::ErrCode::InvalidField), error)));
        return;
    }

    if (msg.type != sh::MsgType::Control) {
        emit logMessage(QStringLiteral("? 收到非控制报文 %1，已忽略").arg(msg.typeText));
        return;
    }

    emit logMessage(QStringLiteral("↓ 服务端收到 %1").arg(QString::fromUtf8(frame).trimmed()));

    SimDevice* dev = m_manager->find(msg.deviceId);
    if (!dev) {
        socket->write(sh::toFrame(sh::makeError(msg.deviceId, msg.seq,
                                                QDateTime::currentMSecsSinceEpoch(),
                                                int(sh::ErrCode::NotFound),
                                                QStringLiteral("设备不存在"))));
        emit logMessage(QStringLiteral("✗ 找不到设备 %1").arg(msg.deviceId));
        return;
    }
    dev->handleControl(msg);
}

void SimServer::onDisconnected()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket)
        return;
    delete m_framers.take(socket);
    emit logMessage(QStringLiteral("○ 客户端断开 %1").arg(socket->peerAddress().toString()));
    socket->deleteLater();
    emit clientCountChanged(clientCount());
}

void SimServer::onDeviceAdded(SimDevice* device)
{
    if (!device)
        return;
    connect(device, &SimDevice::frameReady, this, &SimServer::broadcastFrame,
            Qt::UniqueConnection);

    for (QTcpSocket* socket : m_framers.keys()) {
        sendRegister(socket, device);
        device->forceReport();
    }
}

void SimServer::broadcastFrame(const QByteArray& frame)
{
    for (QTcpSocket* socket : m_framers.keys()) {
        if (socket->state() == QAbstractSocket::ConnectedState)
            socket->write(frame);
    }
}
