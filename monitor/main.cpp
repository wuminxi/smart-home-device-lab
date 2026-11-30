#include "common/applog.h"
#include "monitor/dbmanager.h"
#include "monitor/monitorclient.h"
#include "monitor/monitorwindow.h"

#include <QApplication>
#include <QMessageBox>
#include <QTimer>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("SmartHomeMonitor"));
    QApplication::setOrganizationName(QStringLiteral("DGUT-SE-2024"));
    sh::installFileLogger(QStringLiteral("monitor"));

    DbManager db;
    QString error;
    if (!db.open(&error))
        QMessageBox::critical(nullptr, QStringLiteral("数据库初始化失败"), error);

    MonitorClient client;
    MonitorWindow window(&client, &db);
    window.show();

    // 启动后自动尝试连接本机模拟器，省去演示时的手动点击。
    QTimer::singleShot(1200, &client, [&client]() {
        if (!client.isConnected())
            client.connectTo(QStringLiteral("127.0.0.1"), 9527);
    });

    return app.exec();
}
