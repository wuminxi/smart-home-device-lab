#include "monitor/monitorclient.h"

#include <QAbstractSocket>
#include <QTcpSocket>
#include <QTimer>

MonitorClient::MonitorClient(QObject* parent) : QObject(parent)
{
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &MonitorClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &MonitorClient::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &MonitorClient::onReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &MonitorClient::onSocketError);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(3000);
    connect(m_reconnectTimer, &QTimer::timeout, this, &MonitorClient::tryReconnect);
}

void MonitorClient::connectTo(const QString& host, quint16 port)
{
    m_host = host;
    m_port = port;
    m_manualClose = false;

    if (m_socket->state() != QAbstractSocket::UnconnectedState)
        m_socket->abort();

    m_reconnectTimer->stop();
    m_framer.clear();
    m_socket->connectToHost(host, port);
    emit stateChanged(QStringLiteral("连接中…"));
    emit logText(QStringLiteral("… 正在连接 %1:%2").arg(host).arg(port));
}

void MonitorClient::disconnectFrom()
{
    m_manualClose = true;
    m_reconnectTimer->stop();
    m_socket->abort();
    emit stateChanged(QStringLiteral("未连接"));
}

bool MonitorClient::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void MonitorClient::onConnected()
{
    m_reconnectTimer->stop();
    emit stateChanged(QStringLiteral("已连接"));
    emit logText(QStringLiteral("● 已连接 %1:%2").arg(m_host).arg(m_port));
    emit connected();
}

void MonitorClient::onDisconnected()
{
    emit stateChanged(QStringLiteral("连接断开"));
    emit logText(QStringLiteral("✗ 连接已断开"));
    emit disconnected();

    if (!m_manualClose && m_autoReconnect) {
        m_reconnectTimer->start();
        emit reconnectScheduled(3000);
        emit logText(QStringLiteral("… 3 秒后自动重连"));
    }
}

void MonitorClient::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error)
    emit logText(QStringLiteral("✗ 套接字错误：%1").arg(m_socket->errorString()));
    if (m_socket->state() == QAbstractSocket::UnconnectedState && !m_manualClose
        && m_autoReconnect && !m_reconnectTimer->isActive()) {
        m_reconnectTimer->start();
        emit reconnectScheduled(3000);
    }
}

void MonitorClient::tryReconnect()
{
    if (m_manualClose || isConnected())
        return;
    emit logText(QStringLiteral("… 尝试重连 %1:%2").arg(m_host).arg(m_port));
    m_socket->abort();
    m_socket->connectToHost(m_host, m_port);
}

void MonitorClient::onReadyRead()
{
    m_framer.append(m_socket->readAll());
    const QList<QByteArray> frames = m_framer.takeFrames();
    for (const QByteArray& frame : frames) {
        sh::Msg msg;
        QString error;
        const QString raw = QString::fromUtf8(frame).trimmed();
        if (!sh::parseFrame(frame, &msg, &error)) {
            emit logText(QStringLiteral("✗ 收到非法报文：%1 | %2").arg(error, raw));
            continue;
        }
        emit frameReceived(msg, raw);
    }
}

void MonitorClient::sendMsg(const sh::Msg& msg)
{
    sendRaw(sh::toFrame(msg));
}

void MonitorClient::sendRaw(const QByteArray& frame)
{
    if (!isConnected()) {
        emit logText(QStringLiteral("✗ 未连接，发送被忽略"));
        return;
    }
    m_socket->write(frame);
    emit frameSent(QString::fromUtf8(frame).trimmed());
}
