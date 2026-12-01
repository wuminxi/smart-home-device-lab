#include "common/applog.h"
#include "common/theme.h"
#include "sim/devicemanager.h"
#include "sim/simserver.h"
#include "sim/simwindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("SmartHomeSimulator"));
    QApplication::setOrganizationName(QStringLiteral("DGUT-SE-2024"));
    sh::applyWarmTheme(&app);
    sh::installFileLogger(QStringLiteral("sim"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption portOption(QStringList{QStringLiteral("p"), QStringLiteral("port")},
                                  QStringLiteral("监听端口，默认 9527"),
                                  QStringLiteral("port"), QStringLiteral("9527"));
    parser.addOption(portOption);
    QCommandLineOption shotOption(QStringLiteral("shot"),
                                  QStringLiteral("启动后延时保存窗口截图到指定 PNG 路径（材料取证用）"),
                                  QStringLiteral("path"));
    parser.addOption(shotOption);
    parser.process(app);

    DeviceManager manager;
    // 设备清单要在监听之前就备好：否则客户端可能比界面先连进来，
    // 那一瞬间设备池还是空的，注册广播推不出去。
    manager.seedDefaults();
    SimServer server(&manager);

    // 先占住端口再建界面：界面初始化（表格、字体、样式）耗时几百毫秒到数秒，
    // 若放在监听之后，脚本或监控端在窗口还没画完时连过来会拿到 ConnectionRefused。
    QString listenError;
    const quint16 port = quint16(parser.value(portOption).toUShort());
    if (!server.start(port, &listenError))
        qWarning() << "listen failed:" << listenError;

    SimWindow window(&manager, &server);
    window.show();

    if (parser.isSet(shotOption)) {
        const QString path = parser.value(shotOption);
        QTimer::singleShot(6000, &window, [&window, path]() {
            const bool ok = window.grab().save(path);
            qInfo() << "shot:" << path << (ok ? "ok" : "failed");
        });
    }

    // 建界面期间事件循环还没跑起来，已排队进来的客户端要等到 exec 才会被 accept。
    // 这里先处理一轮事件，把注册广播立刻推出去，脚本连上就能拿到设备清单。
    QApplication::processEvents();

    return app.exec();
}
