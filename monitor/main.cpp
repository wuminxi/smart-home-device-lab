#include "common/applog.h"
#include "common/theme.h"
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
    sh::applyWarmTheme(&app);
    sh::installFileLogger(QStringLiteral("monitor"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption shotOption(QStringLiteral("shot"),
                                  QStringLiteral("延时保存窗口截图到指定 PNG 路径（材料取证用）"),
                                  QStringLiteral("path"));
    parser.addOption(shotOption);

    // 演示/取证用：启动后自动弹出某台设备的状态卡片（等价于在看板上点这台设备）
    QCommandLineOption popupOption(QStringLiteral("demo-popup"),
                                   QStringLiteral("启动后弹出指定设备的状态卡片（演示与截图用）"),
                                   QStringLiteral("device_id"));
    parser.addOption(popupOption);

    // 演示/取证用：启动后打开批量控制对话框，按「客厅」分组统一开机并截图
    QCommandLineOption batchOption(QStringLiteral("demo-batch"),
                                   QStringLiteral("启动后演示按房间批量开机（配合 --shot 抓结果）"));
    parser.addOption(batchOption);

    // 演示/取证用：启动后切到指定页签（0 户型看板 / 2 场景联动 / 3 事件与统计 …）
    QCommandLineOption tabOption(QStringLiteral("tab"),
                                 QStringLiteral("启动后切到指定页签下标（演示与截图用）"),
                                 QStringLiteral("index"));
    parser.addOption(tabOption);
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
    if (parser.isSet(shotOption)) {        const QString path = parser.value(shotOption);
        QTimer::singleShot(8000, &window, [&window, path]() {
            const bool ok = window.grab().save(path);
            qInfo() << "shot:" << path << (ok ? "ok" : "failed");
        });
    }

    if (parser.isSet(popupOption)) {
        const QString id = parser.value(popupOption);
        if (parser.isSet(shotOption))
            window.setPopupShotPath(parser.value(shotOption));
        QTimer::singleShot(9000, &window, [&window, id]() { window.openDevicePopup(id); });
    }

    if (parser.isSet(tabOption)) {
        const int index = parser.value(tabOption).toInt();
        QTimer::singleShot(3000, &window, [&window, index]() { window.showTab(index); });
    }

    if (parser.isSet(batchOption)) {
        const QString path = parser.isSet(shotOption) ? parser.value(shotOption) : QString();
        QTimer::singleShot(9000, &window, [&window, path]() { window.openBatchDialog(true, path); });
    }

    return app.exec();
}
