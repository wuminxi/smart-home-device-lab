#pragma once

#include <QString>

class QApplication;

namespace sh {

// 暖色主题：淡米色纸纹底 + 圆角按钮 + 柔和表格配色，两端界面共用一套
QString warmStyleSheet();
void applyWarmTheme(QApplication* app);

} // namespace sh
