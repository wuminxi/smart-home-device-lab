#include "common/applog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QTextStream>

namespace {

QFile g_logFile;
QMutex g_logMutex;
QString g_logPath;

void messageHandler(QtMsgType type, const QMessageLogContext&, const QString& msg)
{
    const char* level = "INFO";
    switch (type) {
    case QtDebugMsg: level = "DEBUG"; break;
    case QtInfoMsg: level = "INFO"; break;
    case QtWarningMsg: level = "WARN"; break;
    case QtCriticalMsg: level = "ERROR"; break;
    case QtFatalMsg: level = "FATAL"; break;
    }

    const QString line = QStringLiteral("[%1][%2] %3\n")
                             .arg(QDateTime::currentDateTime().toString(
                                 QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
                                  QLatin1String(level), msg);

    QMutexLocker locker(&g_logMutex);
    if (g_logFile.isOpen()) {
        g_logFile.write(line.toUtf8());
        g_logFile.flush();
    }
}

} // namespace

namespace sh {

void installFileLogger(const QString& tag)
{
    g_logMutex.lock();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                        + QStringLiteral("/logs");
    QDir().mkpath(dir);
    g_logPath = dir + QStringLiteral("/") + tag + QStringLiteral(".log");
    g_logFile.setFileName(g_logPath);
    const bool opened = g_logFile.open(QIODevice::Append | QIODevice::Text);
    g_logMutex.unlock();

    qInstallMessageHandler(messageHandler);
    qInfo() << "logger started:" << g_logPath << (opened ? "ok" : "open failed");
}

QString logFilePath()
{
    QMutexLocker locker(&g_logMutex);
    return g_logPath;
}

} // namespace sh
