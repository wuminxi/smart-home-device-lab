#include "common/applog.h"
#include "sim/devicemanager.h"
#include "sim/simserver.h"
#include "sim/simwindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("SmartHomeSimulator"));
    QApplication::setOrganizationName(QStringLiteral("DGUT-SE-2024"));
    sh::installFileLogger(QStringLiteral("sim"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption portOption(QStringList{QStringLiteral("p"), QStringLiteral("port")},
                                  QStringLiteral("监听端口，默认 9527"),
                                  QStringLiteral("port"), QStringLiteral("9527"));
    parser.addOption(portOption);
    parser.process(app);

    DeviceManager manager;
    SimServer server(&manager);
    SimWindow window(&manager, &server);

    QString listenError;
    const quint16 port = quint16(parser.value(portOption).toUShort());
    if (!server.start(port, &listenError))
        qWarning() << "listen failed:" << listenError;

    window.show();

    return app.exec();
}
