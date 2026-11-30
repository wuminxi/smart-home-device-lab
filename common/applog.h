#pragma once

#include <QString>

namespace sh {

// 把 qDebug/qWarning 等写到 %APPDATA%/<AppName>/logs/<tag>.log，GUI 程序没有控制台也能查问题。
void installFileLogger(const QString& tag);
QString logFilePath();

} // namespace sh
