#include "common/theme.h"

#include <QApplication>

namespace sh {

QString warmStyleSheet()
{
    // 配色围绕"家里的木质与暖灯"：米白底、焦糖按钮、浅驼色表格分隔
    return QStringLiteral(R"(
QMainWindow {
    background-image: url(:/ui/paper.jpg);
    background-repeat: repeat;
}
QWidget#centralRoot {
    background: transparent;
}
QWidget {
    color: #4a3728;
    font-family: "Microsoft YaHei UI", "Microsoft YaHei";
    font-size: 10pt;
}
QPushButton {
    background: #fbeee0;
    border: 1px solid #e3c7a6;
    border-radius: 10px;
    padding: 5px 14px;
    color: #6b4a30;
}
QPushButton:hover {
    background: #fdf5ea;
    border-color: #d9a877;
}
QPushButton:pressed {
    background: #f2ddc4;
}
QPushButton:checked {
    background: #f0d3b0;
    border-color: #cf9762;
}
QPushButton:disabled {
    color: #b6a493;
    background: #f5efe7;
    border-color: #e8dfd3;
}
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: #fffdf8;
    border: 1px solid #e6d5bd;
    border-radius: 8px;
    padding: 3px 8px;
    selection-background-color: #f3ddc2;
    selection-color: #4a3728;
}
QComboBox::drop-down {
    border: none;
    width: 18px;
}
QComboBox QAbstractItemView {
    background: #fffdf8;
    border: 1px solid #e6d5bd;
    selection-background-color: #f6e5cd;
    selection-color: #4a3728;
}
QPlainTextEdit {
    background: #fffdf8;
    border: 1px solid #e6d5bd;
    border-radius: 8px;
}
QTabWidget::pane {
    border: 1px solid #ecdcc6;
    border-radius: 12px;
    background: #fffdf8;
    top: -1px;
}
QTabBar::tab {
    background: #f7ead7;
    border: 1px solid #ecdcc6;
    border-bottom: none;
    border-top-left-radius: 10px;
    border-top-right-radius: 10px;
    padding: 6px 16px;
    margin-right: 4px;
    color: #7a6350;
}
QTabBar::tab:selected {
    background: #fffdf8;
    color: #a9622f;
    font-weight: bold;
}
QTabBar::tab:hover:!selected {
    background: #fbf1e3;
}
QTableView, QTableWidget {
    background: #fffdf8;
    alternate-background-color: #fdf7ee;
    gridline-color: #f2e6d5;
    selection-background-color: #f6dfc2;
    selection-color: #4a3728;
    border: none;
}
QHeaderView::section {
    background: #f8eedd;
    border: none;
    border-bottom: 1px solid #ecdcc6;
    padding: 5px 6px;
    color: #6e5642;
    font-weight: bold;
}
QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 2px;
}
QScrollBar::handle:vertical {
    background: #e4c9a8;
    border-radius: 5px;
    min-height: 30px;
}
QScrollBar::handle:vertical:hover {
    background: #d3ac82;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
QScrollBar:horizontal {
    background: transparent;
    height: 10px;
    margin: 2px;
}
QScrollBar::handle:horizontal {
    background: #e4c9a8;
    border-radius: 5px;
    min-width: 30px;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}
QSlider::groove:horizontal {
    height: 6px;
    background: #f1e2cd;
    border-radius: 3px;
}
QSlider::sub-page:horizontal {
    background: #e0a86f;
    border-radius: 3px;
}
QSlider::handle:horizontal {
    background: #d08c4a;
    width: 16px;
    margin: -6px 0;
    border-radius: 8px;
}
QCheckBox {
    spacing: 6px;
}
QProgressBar {
    background: #fbeee0;
    border: 1px solid #e6d5bd;
    border-radius: 8px;
    height: 16px;
    text-align: center;
    color: #6e5642;
}
QProgressBar::chunk {
    background: #d08c4a;
    border-radius: 7px;
}
QStatusBar {
    background: #f7ead7;
    color: #6e5642;
    border-top: 1px solid #ecdcc6;
}
QStatusBar::item {
    border: none;
}
QToolTip {
    background: #fffdf8;
    color: #5b4636;
    border: 1px solid #e6d5bd;
    padding: 4px 6px;
}
QSplitter::handle {
    background: #f2e6d6;
}
QDialog {
    background: #fdf9f2;
}
)");
}

void applyWarmTheme(QApplication* app)
{
    if (app)
        app->setStyleSheet(warmStyleSheet());
}

} // namespace sh
