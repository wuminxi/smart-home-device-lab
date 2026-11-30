#pragma once

#include <QMainWindow>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class DeviceManager;
class SimDevice;
class SimServer;

// 模拟器界面：只管造设备、配行为和看日志，真正的报文全部走 TCP。
class SimWindow : public QMainWindow
{
    Q_OBJECT

public:
    SimWindow(DeviceManager* manager, SimServer* server, QWidget* parent = nullptr);

private slots:
    void rebuildTable();
    void updateLiveCells();
    void onRowSelected();
    void onAddClicked();
    void onRemoveClicked();
    void onApplyClicked();
    void onToggleOnline();
    void onToggleServer();
    void onSeedClicked();
    void onKickClicked();
    void appendLog(const QString& line);

private:
    void buildUi();
    void fillFormFrom(SimDevice* device);
    SimDevice* selectedDevice() const;
    QString currentType() const;

    DeviceManager* m_manager = nullptr;
    SimServer* m_server = nullptr;

    QTableWidget* m_table = nullptr;
    QLineEdit* m_idEdit = nullptr;
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_roomEdit = nullptr;
    QComboBox* m_typeBox = nullptr;
    QComboBox* m_patternBox = nullptr;
    QComboBox* m_ackBox = nullptr;
    QSpinBox* m_intervalBox = nullptr;
    QSpinBox* m_delayBox = nullptr;
    QSpinBox* m_portBox = nullptr;
    QPushButton* m_serverBtn = nullptr;
    QPushButton* m_onlineBtn = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPlainTextEdit* m_log = nullptr;

    bool m_loadingRow = false;
};
