#pragma once

#include "common/protocol.h"
#include "monitor/alarmwatcher.h"
#include "monitor/rulesengine.h"

#include <QHash>
#include <QMainWindow>
#include <QString>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFile;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QSqlDatabase;
class QSortFilterProxyModel;
class QTabWidget;
class QTableWidget;
class QTableView;

class ChartWidget;
class DbManager;
class DeviceTableModel;
class EventModel;
class FloorPlanWidget;
class MonitorClient;
struct DeviceRow;

struct PendingCmd {
    QString deviceId;
    QString command;
    qint64 sentTs = 0;
    bool batch = false;   // 由批量控制下发，应答/超时都要回填到批量进度
};

// 监控端主界面：设备列表、详情控制、通信日志、事件统计、手动报文。
class MonitorWindow : public QMainWindow
{
    Q_OBJECT

public:
    MonitorWindow(MonitorClient* client, DbManager* db, QWidget* parent = nullptr);

    // 演示/取证入口：直接弹出某台设备的状态卡片，等同在看板上点该设备
    void openDevicePopup(const QString& id) { showDevicePopup(id); }
    // 演示/取证入口：弹窗弹出后自动抓一张 PNG（传空串则关闭该行为）
    void setPopupShotPath(const QString& path) { m_popupShotPath = path; }
    // 批量控制：按范围/房间/类型圈选设备后统一开关
    void openBatchDialog(bool demo = false, const QString& shotPath = QString());
    // 演示/取证入口：切到指定页签，省去手动点击
    void showTab(int index) { if (m_tabs && index >= 0 && index < m_tabs->count()) m_tabs->setCurrentIndex(index); }

private slots:
    void onToggleConnect();
    void onConnected();
    void onDisconnected();
    void onFrame(const sh::Msg& msg, const QString& raw);
    void onFrameSent(const QString& raw);
    void onClientLog(const QString& text);
    void onStateChanged(const QString& text);
    void onReconnectScheduled(int delayMs);
    void onDeviceSelectionChanged();
    void onSliderReleased();
    void onSliderValueChanged(int value);
    void onSwitchOn();
    void onSwitchOff();
    void onReadState();
    void onExportCsv();
    void onToggleRecord();
    void onSendManual();
    void onInsertTemplate();
    void onWatchdog();

private:
    void buildUi();
    void buildRulePage();
    void buildAlarmPage();
    void refreshRuleTable();
    void onNewRule();
    void onDeleteRule();
    void onToggleRule();
    void evaluateRules();
    void evaluateAlarms();
    void addAlarmRow(const AlarmHit& hit);
    QVector<RuleSnapshot> ruleSnapshots() const;
    QVector<AlarmSample> alarmSamples() const;
    QStringList metricsFor(const QString& devType) const;
    QString deviceLabel(const QString& id) const;
    void appendFrameLog(const QString& arrow, const sh::Msg& msg, const QString& raw);
    void appendPlainLog(const QString& text);
    void updateStats();
    void selectFirstIfNone();
    void selectDeviceInTable(const QString& id);
    void showDevicePopup(const QString& id);
    void refreshDetail(const DeviceRow& row);
    void sendControl(const QString& deviceId, const QString& command, const QJsonObject& params);
    void resolvePending(qint64 seq, int code, const QString& message);
    void writeRecord(const QString& direction, const QString& raw);
    QString selectedDeviceId() const;
    void setConnectedUi(bool connected);
    void raiseEvent(const QString& deviceId, const QString& level, const QString& kind,
                    const QString& detail);

    MonitorClient* m_client = nullptr;
    DbManager* m_db = nullptr;
    DeviceTableModel* m_deviceModel = nullptr;
    QSortFilterProxyModel* m_proxy = nullptr;
    EventModel* m_eventModel = nullptr;
    ChartWidget* m_chart = nullptr;
    FloorPlanWidget* m_floorPlan = nullptr;
    RulesEngine* m_rules = nullptr;
    AlarmWatcher* m_alarms = nullptr;

    QTableWidget* m_ruleTable = nullptr;
    QLabel* m_ruleStat = nullptr;
    QTableWidget* m_limitTable = nullptr;
    QTableWidget* m_alarmTable = nullptr;
    QWidget* m_alarmEmpty = nullptr;
    QLabel* m_alarmStat = nullptr;
    int m_warnCount = 0;
    int m_errorCount = 0;

    QLineEdit* m_hostEdit = nullptr;
    QSpinBox* m_portSpin = nullptr;
    QPushButton* m_connectBtn = nullptr;
    QPushButton* m_recordBtn = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QCheckBox* m_onlyCmdCheck = nullptr;

    QTableView* m_deviceTable = nullptr;
    QTableView* m_eventTable = nullptr;
    QTabWidget* m_tabs = nullptr;
    QPlainTextEdit* m_logView = nullptr;
    QPlainTextEdit* m_manualEdit = nullptr;

    QLabel* m_lblId = nullptr;
    QLabel* m_lblType = nullptr;
    QLabel* m_lblOnline = nullptr;
    QLabel* m_lblLast = nullptr;
    QLabel* m_lblValue = nullptr;
    QLabel* m_lblAck = nullptr;
    QLabel* m_sliderLabel = nullptr;
    QWidget* m_adjustBox = nullptr;
    QSlider* m_valueSlider = nullptr;
    QPushButton* m_onBtn = nullptr;
    QPushButton* m_offBtn = nullptr;
    QPushButton* m_readBtn = nullptr;

    QLabel* m_statRx = nullptr;
    QLabel* m_statTx = nullptr;
    QLabel* m_statErr = nullptr;
    QLabel* m_statRtt = nullptr;
    QLabel* m_statPending = nullptr;

    QHash<qint64, PendingCmd> m_pending;
    qint64 m_outSeq = 1000;
    int m_rxCount = 0;
    int m_txCount = 0;
    int m_errCount = 0;
    qint64 m_rttSum = 0;
    int m_rttCount = 0;

    QFile* m_recordFile = nullptr;
    bool m_loadingDetail = false;
    bool m_detailHasDevice = false;
    QString m_popupShotPath;

    // 批量控制状态：一条命令一个 pending，批量命令单独计数，最后回报成功/失败/超时
    class BatchDialog* m_batchDlg = nullptr;
    bool m_batchSending = false;
    int m_batchTotal = 0;
    int m_batchDone = 0;
    int m_batchOk = 0;
    int m_batchFail = 0;
    int m_batchTimeout = 0;
    int m_batchSkipped = 0;
    void startBatch(const QStringList& ids, bool on);
    void updateBatchProgress();
};
