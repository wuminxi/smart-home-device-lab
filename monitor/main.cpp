#include "common/applog.h"
#include "monitor/dbmanager.h"
#include "monitor/monitorclient.h"
#include "monitor/monitorwindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QTimer>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("SmartHomeMonitor"));
    QApplication::setOrganizationName(QStringLiteral("DGUT-SE-2024"));
    sh::installFileLogger(QStringLiteral("monitor"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption shotOption(QStringLiteral("shot"),
                                  QStringLiteral("延时保存窗口截图到指定 PNG 路径（材料取证用）"),
                                  QStringLiteral("path"));
    parser.addOption(shotOption);
    parser.process(app);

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

    // 取证模式：等链接建立、曲线有采样点之后再抓窗口，避免截到空表。
    if (parser.isSet(shotOption)) {
        const QString path = parser.value(shotOption);
        QTimer::singleShot(8000, &window, [&window, path]() {
            const bool ok = window.grab().save(path);
            qInfo() << "shot:" << path << (ok ? "ok" : "failed");
        });
    }

    return app.exec();
}
