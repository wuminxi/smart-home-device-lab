#pragma once

#include "common/framer.h"
#include "common/protocol.h"

#include <QAbstractSocket>
#include <QObject>
#include <QString>

class QTcpSocket;
class QTimer;

// 监控端的连接管理：负责建连、断线重连、行协议分帧和收发计数。
// 界面只跟信号打交道，不直接碰 socket。
class MonitorClient : public QObject
{
    Q_OBJECT

public:
    explicit MonitorClient(QObject* parent = nullptr);

    void connectTo(const QString& host, quint16 port);
    void disconnectFrom();
    bool isConnected() const;
    QString host() const { return m_host; }
    quint16 port() const { return m_port; }

    void setAutoReconnect(bool on) { m_autoReconnect = on; }
    bool autoReconnect() const { return m_autoReconnect; }

    void sendMsg(const sh::Msg& msg);
    void sendRaw(const QByteArray& frame);

signals:
    void connected();
    void disconnected();
    void frameReceived(const sh::Msg& msg, const QString& raw);
    void frameSent(const QString& raw);
    void logText(const QString& text);
    void stateChanged(const QString& stateText);
    void reconnectScheduled(int delayMs);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);
    void tryReconnect();

private:
    QTcpSocket* m_socket = nullptr;
    sh::LineFramer m_framer;
    QTimer* m_reconnectTimer = nullptr;
    QString m_host = QStringLiteral("127.0.0.1");
    quint16 m_port = 9527;
    bool m_autoReconnect = true;
    bool m_manualClose = false;
};
