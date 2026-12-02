#include "monitor/monitorwindow.h"

#include "common/bannerwidget.h"
#include "common/devicespec.h"
#include "monitor/batchdialog.h"
#include "monitor/chartwidget.h"
#include "monitor/dbmanager.h"
#include "monitor/devicemodel.h"
#include "monitor/eventmodel.h"
#include "monitor/floorplanwidget.h"
#include "monitor/monitorclient.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSlider>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QString nowText()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
}

QString timeOf(qint64 ts)
{
    return ts > 0 ? QDateTime::fromMSecsSinceEpoch(ts).toString(QStringLiteral("HH:mm:ss"))
                  : QStringLiteral("-");
}
} // namespace

MonitorWindow::MonitorWindow(MonitorClient* client, DbManager* db, QWidget* parent)
    : QMainWindow(parent), m_client(client), m_db(db)
{
    m_deviceModel = new DeviceTableModel(this);
    m_eventModel = new EventModel(this);
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_deviceModel);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setFilterKeyColumn(-1);

    // 场景联动规则从 JSON 载入；文件不存在时引擎自己铺示例规则
    m_rules = new RulesEngine(this);
    m_rules->load();

    // 阈值告警：默认区间按设备量程生成，用户改过的值从 alarms.json 覆盖
    m_alarms = new AlarmWatcher(this);
    m_alarms->load();

    buildUi();

    connect(m_client, &MonitorClient::connected, this, &MonitorWindow::onConnected);
    connect(m_client, &MonitorClient::disconnected, this, &MonitorWindow::onDisconnected);
    connect(m_client, &MonitorClient::frameReceived, this, &MonitorWindow::onFrame);
    connect(m_client, &MonitorClient::frameSent, this, &MonitorWindow::onFrameSent);
    connect(m_client, &MonitorClient::logText, this, &MonitorWindow::onClientLog);
    connect(m_client, &MonitorClient::stateChanged, this, &MonitorWindow::onStateChanged);
    connect(m_client, &MonitorClient::reconnectScheduled, this,
            &MonitorWindow::onReconnectScheduled);
    connect(m_rules, &RulesEngine::changed, this, &MonitorWindow::refreshRuleTable);

    auto* watchdog = new QTimer(this);
    watchdog->setInterval(1000);
    connect(watchdog, &QTimer::timeout, this, &MonitorWindow::onWatchdog);
    watchdog->start();

    updateStats();
    statusBar()->showMessage(QStringLiteral("数据库：%1").arg(m_db->path()));
}

void MonitorWindow::buildUi()
{
    setWindowTitle(QStringLiteral("智能家居设备监控调试台 - 监控端"));
    resize(1280, 820);

    auto* central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralRoot"));
    auto* root = new QVBoxLayout(central);

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel(QStringLiteral("主机")));
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"));
    m_hostEdit->setMaximumWidth(150);
    top->addWidget(m_hostEdit);

    top->addWidget(new QLabel(QStringLiteral("端口")));
    m_portSpin = new QSpinBox;
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(9527);
    top->addWidget(m_portSpin);

    m_connectBtn = new QPushButton(QStringLiteral("连接"));
    top->addWidget(m_connectBtn);

    m_recordBtn = new QPushButton(QStringLiteral("开始录制"));
    m_recordBtn->setCheckable(true);
    top->addWidget(m_recordBtn);

    auto* exportBtn = new QPushButton(QStringLiteral("导出 CSV"));
    top->addWidget(exportBtn);

    auto* batchBtn = new QPushButton(QStringLiteral("批量控制"));
    top->addWidget(batchBtn);
    connect(batchBtn, &QPushButton::clicked, this, [this]() { openBatchDialog(); });

    top->addSpacing(16);
    m_onlyCmdCheck = new QCheckBox(QStringLiteral("日志只看命令与应答"));
    top->addWidget(m_onlyCmdCheck);
    top->addStretch(1);
    root->addLayout(top);

    auto* splitter = new QSplitter(Qt::Horizontal);

    // 左：设备列表（可过滤）
    auto* left = new QWidget;
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    m_filterEdit = new QLineEdit;
    m_filterEdit->setPlaceholderText(QStringLiteral("按设备ID / 名称 / 房间过滤"));
    m_filterEdit->setClearButtonEnabled(true);
    leftLayout->addWidget(m_filterEdit);

    m_deviceTable = new QTableView;
    m_deviceTable->setModel(m_proxy);
    m_deviceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_deviceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_deviceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_deviceTable->setSortingEnabled(true);
    m_deviceTable->horizontalHeader()->setSortIndicatorShown(false);
    m_deviceTable->horizontalHeader()->setStretchLastSection(true);
    m_deviceTable->verticalHeader()->setVisible(false);
    m_deviceTable->setAlternatingRowColors(true);
    leftLayout->addWidget(m_deviceTable, 1);
    splitter->addWidget(left);

    // 右：功能页签
    m_tabs = new QTabWidget;

    // 户型看板放在第一个页签，连上就能直观看到"家里"哪些设备亮着
    auto* planPage = new QWidget;
    auto* planLayout = new QVBoxLayout(planPage);
    planLayout->addWidget(new sh::BannerWidget(QStringLiteral(":/ui/home-banner.jpg"), 76));

    auto* planBar = new QHBoxLayout;
    auto* planHint = new QLabel(
        QStringLiteral("内置示意户型：设备按所在房间摆进对应房间，颜色和圆点表示开关与在线状态"));
    planHint->setStyleSheet(QStringLiteral("color:#5f6368;"));
    planBar->addWidget(planHint);
    planBar->addStretch(1);
    planLayout->addLayout(planBar);

    m_floorPlan = new FloorPlanWidget;
    planLayout->addWidget(m_floorPlan, 1);
    auto* legend = new QLabel(
        QStringLiteral("<span style='color:#d98e4a'>■</span> 在线 · 开机　"
                       "<span style='color:#ffffff;background:#fffdf8;border:1px solid #ddcdb6'>■</span> 在线 · 关机　"
                       "<span style='color:#cfc3b2'>▨</span> 离线　"
                       "<span style='color:#c25b3a'>▮</span> 当前选中　"
                       "（点卡片弹出设备状态，可直接打开详情页调节）"));
    legend->setTextFormat(Qt::RichText);
    planLayout->addWidget(legend);
    m_tabs->addTab(planPage, QStringLiteral("户型看板"));

    auto* detail = new QWidget;
    auto* detailLayout = new QVBoxLayout(detail);
    auto* infoBox = new QFormLayout;
    m_lblId = new QLabel(QStringLiteral("-"));
    m_lblType = new QLabel(QStringLiteral("-"));
    m_lblOnline = new QLabel(QStringLiteral("-"));
    m_lblLast = new QLabel(QStringLiteral("-"));
    m_lblValue = new QLabel(QStringLiteral("-"));
    infoBox->addRow(QStringLiteral("设备ID"), m_lblId);
    infoBox->addRow(QStringLiteral("类型"), m_lblType);
    infoBox->addRow(QStringLiteral("状态"), m_lblOnline);
    infoBox->addRow(QStringLiteral("最后上报"), m_lblLast);
    infoBox->addRow(QStringLiteral("当前值"), m_lblValue);
    detailLayout->addLayout(infoBox);

    // 只有可调设备才显示这一行；传感器、门锁这类没有连续量，整行收起来
    m_adjustBox = new QWidget;
    auto* sliderRow = new QHBoxLayout(m_adjustBox);
    sliderRow->setContentsMargins(0, 0, 0, 0);
    sliderRow->addWidget(new QLabel(QStringLiteral("调节")));
    m_valueSlider = new QSlider(Qt::Horizontal);
    m_valueSlider->setRange(0, 100);
    m_valueSlider->setValue(50);
    sliderRow->addWidget(m_valueSlider, 1);
    m_sliderLabel = new QLabel(QStringLiteral("50"));
    m_sliderLabel->setMinimumWidth(40);
    sliderRow->addWidget(m_sliderLabel);
    detailLayout->addWidget(m_adjustBox);
    m_adjustBox->setVisible(false);

    auto* btnRow = new QHBoxLayout;
    m_onBtn = new QPushButton(QStringLiteral("开灯"));
    m_offBtn = new QPushButton(QStringLiteral("关灯"));
    m_readBtn = new QPushButton(QStringLiteral("读取状态"));
    btnRow->addWidget(m_onBtn);
    btnRow->addWidget(m_offBtn);
    btnRow->addWidget(m_readBtn);
    btnRow->addStretch(1);
    detailLayout->addLayout(btnRow);
    m_onBtn->setVisible(false);
    m_offBtn->setVisible(false);

    m_lblAck = new QLabel(QStringLiteral("命令结果：-"));
    m_lblAck->setWordWrap(true);
    detailLayout->addWidget(m_lblAck);

    m_chart = new ChartWidget;
    detailLayout->addWidget(m_chart, 1);
    m_tabs->addTab(detail, QStringLiteral("详情与控制"));

    // 场景联动：条件成立自动下发动作，规则可增删与启停
    buildRulePage();

    // 阈值告警：分级别记录越界与接近边界
    buildAlarmPage();

    // 通信日志
    m_logView = new QPlainTextEdit;
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(600);
    m_logView->setStyleSheet(QStringLiteral("font-family: Consolas, monospace;"));
    m_tabs->addTab(m_logView, QStringLiteral("通信日志"));

    // 事件与统计
    auto* events = new QWidget;
    auto* eventLayout = new QVBoxLayout(events);
    auto* statRow = new QHBoxLayout;
    m_statRx = new QLabel;
    m_statTx = new QLabel;
    m_statErr = new QLabel;
    m_statRtt = new QLabel;
    m_statPending = new QLabel;
    for (QLabel* l : {m_statRx, m_statTx, m_statErr, m_statRtt, m_statPending}) {
        l->setMinimumWidth(120);
        statRow->addWidget(l);
    }
    statRow->addStretch(1);
    eventLayout->addLayout(statRow);

    m_eventTable = new QTableView;
    m_eventTable->setModel(m_eventModel);
    m_eventTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_eventTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_eventTable->horizontalHeader()->setStretchLastSection(true);
    m_eventTable->verticalHeader()->setVisible(false);
    eventLayout->addWidget(m_eventTable, 1);
    m_tabs->addTab(events, QStringLiteral("事件与统计"));

    // 手动报文
    auto* manual = new QWidget;
    auto* manualLayout = new QVBoxLayout(manual);
    manualLayout->addWidget(new QLabel(QStringLiteral("直接手敲一行 JSON 报文，用于协议调试（例如构造缺字段的非法报文）")));
    m_manualEdit = new QPlainTextEdit;
    m_manualEdit->setPlaceholderText(QStringLiteral(
        "{\"v\":1,\"type\":\"control\",\"device_id\":\"light-01\",\"seq\":2001,\"ts\":0,"
        "\"payload\":{\"command\":\"set_brightness\",\"params\":{\"value\":60}}}"));
    m_manualEdit->setStyleSheet(QStringLiteral("font-family: Consolas, monospace;"));
    manualLayout->addWidget(m_manualEdit, 1);
    auto* manualRow = new QHBoxLayout;
    auto* templateBtn = new QPushButton(QStringLiteral("插入模板"));
    auto* sendBtn = new QPushButton(QStringLiteral("发送报文"));
    manualRow->addWidget(templateBtn);
    manualRow->addWidget(sendBtn);
    manualRow->addStretch(1);
    manualLayout->addLayout(manualRow);
    m_tabs->addTab(manual, QStringLiteral("手动报文"));

    splitter->addWidget(m_tabs);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 4);
    root->addWidget(splitter, 1);

    setCentralWidget(central);

    connect(m_connectBtn, &QPushButton::clicked, this, &MonitorWindow::onToggleConnect);
    connect(m_recordBtn, &QPushButton::clicked, this, &MonitorWindow::onToggleRecord);
    connect(exportBtn, &QPushButton::clicked, this, &MonitorWindow::onExportCsv);
    connect(m_filterEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_proxy->setFilterFixedString(text);
    });
    connect(m_deviceTable->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &MonitorWindow::onDeviceSelectionChanged);
    connect(m_valueSlider, &QSlider::sliderReleased, this, &MonitorWindow::onSliderReleased);
    connect(m_valueSlider, &QSlider::valueChanged, this,
            &MonitorWindow::onSliderValueChanged);
    connect(m_onBtn, &QPushButton::clicked, this, &MonitorWindow::onSwitchOn);
    connect(m_offBtn, &QPushButton::clicked, this, &MonitorWindow::onSwitchOff);
    connect(m_readBtn, &QPushButton::clicked, this, &MonitorWindow::onReadState);
    connect(templateBtn, &QPushButton::clicked, this, &MonitorWindow::onInsertTemplate);
    connect(sendBtn, &QPushButton::clicked, this, &MonitorWindow::onSendManual);
    connect(m_floorPlan, &FloorPlanWidget::deviceClicked, this, [this](const QString& id) {
        // 平面图上点卡片 → 左侧表选中同一台设备，并弹出这台设备的状态卡片
        selectDeviceInTable(id);
        showDevicePopup(id);
    });
}

QString MonitorWindow::deviceLabel(const QString& id) const
{
    const int row = m_deviceModel->rowOf(id);
    if (row < 0)
        return id;
    const DeviceRow* r = m_deviceModel->rowAt(row);
    if (!r)
        return id;
    return QStringLiteral("%1（%2 · %3）").arg(r->name, r->id, r->room);
}

QStringList MonitorWindow::metricsFor(const QString& devType) const
{
    // 规则判定只认数值指标：开关、锁状态、以及规格表里的主指标
    QStringList metrics;
    const sh::DeviceSpec* spec = sh::specOf(devType);
    if (!spec)
        return metrics;
    if (spec->switchable)
        metrics << QStringLiteral("power");
    if (devType == QLatin1String("lock"))
        metrics << QStringLiteral("locked");
    metrics << spec->metricKey;
    if (devType == QLatin1String("sensor"))
        metrics << QStringLiteral("humidity");
    return metrics;
}

void MonitorWindow::buildRulePage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);

    auto* bar = new QHBoxLayout;
    auto* hint = new QLabel(
        QStringLiteral("条件全部成立时自动下发动作；冷却期内同一规则不会重复触发，命中记录写在「事件与统计」"));
    hint->setStyleSheet(QStringLiteral("color:#8a6f56;"));
    bar->addWidget(hint, 1);
    auto* addBtn = new QPushButton(QStringLiteral("新建规则"));
    auto* delBtn = new QPushButton(QStringLiteral("删除选中"));
    auto* toggleBtn = new QPushButton(QStringLiteral("启用 / 停用"));
    bar->addWidget(addBtn);
    bar->addWidget(delBtn);
    bar->addWidget(toggleBtn);
    layout->addLayout(bar);

    m_ruleTable = new QTableWidget(0, 6);
    m_ruleTable->setHorizontalHeaderLabels({QStringLiteral("启用"), QStringLiteral("规则"),
                                            QStringLiteral("条件"), QStringLiteral("动作"),
                                            QStringLiteral("冷却"), QStringLiteral("最近触发")});
    m_ruleTable->horizontalHeader()->setStretchLastSection(true);
    m_ruleTable->verticalHeader()->setVisible(false);
    m_ruleTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_ruleTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_ruleTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_ruleTable->setColumnWidth(0, 48);
    m_ruleTable->setColumnWidth(1, 160);
    m_ruleTable->setColumnWidth(2, 220);
    m_ruleTable->setColumnWidth(3, 240);
    m_ruleTable->setColumnWidth(4, 70);
    layout->addWidget(m_ruleTable, 1);

    m_ruleStat = new QLabel;
    m_ruleStat->setStyleSheet(QStringLiteral("color:#5f6368;"));
    layout->addWidget(m_ruleStat);

    connect(addBtn, &QPushButton::clicked, this, &MonitorWindow::onNewRule);
    connect(delBtn, &QPushButton::clicked, this, &MonitorWindow::onDeleteRule);
    connect(toggleBtn, &QPushButton::clicked, this, &MonitorWindow::onToggleRule);
    connect(m_ruleTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item->column() != 0)
            return;
        const QString id = item->data(Qt::UserRole).toString();
        m_rules->setEnabled(id, item->checkState() == Qt::Checked);
    });

    m_tabs->addTab(page, QStringLiteral("场景联动"));
    refreshRuleTable();
}

void MonitorWindow::refreshRuleTable()
{
    if (!m_ruleTable)
        return;
    const QVector<AutomationRule>& rules = m_rules->rules();
    m_ruleTable->blockSignals(true);
    m_ruleTable->setRowCount(rules.size());
    int enabled = 0;
    for (int i = 0; i < rules.size(); ++i) {
        const AutomationRule& r = rules.at(i);
        auto* check = new QTableWidgetItem;
        check->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        check->setCheckState(r.enabled ? Qt::Checked : Qt::Unchecked);
        check->setData(Qt::UserRole, r.id);
        m_ruleTable->setItem(i, 0, check);

        QStringList conds;
        for (const RuleCondition& c : r.conditions) {
            conds << QStringLiteral("%1 %2 %3 %4")
                         .arg(deviceLabel(c.deviceId), RulesEngine::metricLabel(c.metric), c.op)
                         .arg(c.value);
        }
        QStringList acts;
        for (const RuleAction& a : r.actions) {
            QString kind;
            if (a.command == QLatin1String("switch"))
                kind = a.params.value(QStringLiteral("on")).toInt() != 0 ? QStringLiteral("开机")
                                                                        : QStringLiteral("关机");
            else if (a.command == QLatin1String("set_lock"))
                kind = a.params.value(QStringLiteral("locked")).toInt() != 0 ? QStringLiteral("上锁")
                                                                             : QStringLiteral("开锁");
            else
                kind = QStringLiteral("设定 %1")
                           .arg(a.params.value(QStringLiteral("value")).toDouble());
            acts << QStringLiteral("%1 %2").arg(deviceLabel(a.deviceId), kind);
        }

        auto* nameItem = new QTableWidgetItem(r.name);
        nameItem->setData(Qt::UserRole, r.id);
        nameItem->setToolTip(QStringLiteral("条件：%1\n动作：%2")
                                 .arg(conds.join(QStringLiteral(" 且 ")),
                                      acts.join(QStringLiteral("；"))));
        m_ruleTable->setItem(i, 1, nameItem);
        m_ruleTable->setItem(i, 2, new QTableWidgetItem(conds.join(QStringLiteral(" 且 "))));
        m_ruleTable->setItem(i, 3, new QTableWidgetItem(acts.join(QStringLiteral("；"))));
        m_ruleTable->setItem(i, 4,
                             new QTableWidgetItem(QStringLiteral("%1 秒").arg(r.cooldownSec)));
        const QString fired = r.lastFireTs > 0
                                  ? QDateTime::fromMSecsSinceEpoch(r.lastFireTs)
                                        .toString(QStringLiteral("HH:mm:ss"))
                                  : QStringLiteral("未触发");
        m_ruleTable->setItem(i, 5, new QTableWidgetItem(fired));
        if (r.enabled)
            ++enabled;
    }
    m_ruleTable->blockSignals(false);
    m_ruleTable->resizeRowsToContents();
    m_ruleStat->setText(QStringLiteral("规则 %1 条 · 启用 %2 条 · %3")
                            .arg(rules.size())
                            .arg(enabled)
                            .arg(m_rules->storagePath()));
}

void MonitorWindow::onToggleRule()
{
    const int row = m_ruleTable ? m_ruleTable->currentRow() : -1;
    if (row < 0)
        return;
    QTableWidgetItem* item = m_ruleTable->item(row, 0);
    if (!item)
        return;
    m_rules->setEnabled(item->data(Qt::UserRole).toString(),
                        item->checkState() != Qt::Checked);
}

void MonitorWindow::onDeleteRule()
{
    const int row = m_ruleTable ? m_ruleTable->currentRow() : -1;
    if (row < 0 || row >= m_rules->rules().size()) {
        QMessageBox::information(this, QStringLiteral("场景联动"),
                                 QStringLiteral("先在上表选中要删除的规则"));
        return;
    }
    const AutomationRule& rule = m_rules->rules().at(row);
    if (QMessageBox::question(this, QStringLiteral("删除规则"),
                              QStringLiteral("确定删除「%1」？").arg(rule.name))
        != QMessageBox::Yes)
        return;
    m_rules->removeRule(rule.id);
}

void MonitorWindow::onNewRule()
{
    if (m_deviceModel->rowCount() == 0) {
        QMessageBox::information(this, QStringLiteral("新建规则"),
                                 QStringLiteral("先连接设备模拟器，有了设备才能配条件和动作"));
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("新建场景联动规则"));
    auto* form = new QFormLayout(&dlg);

    auto* nameEdit = new QLineEdit(QStringLiteral("我的规则"));
    form->addRow(QStringLiteral("规则名"), nameEdit);

    auto* condDev = new QComboBox;
    auto* actDev = new QComboBox;
    for (int i = 0; i < m_deviceModel->rowCount(); ++i) {
        const DeviceRow* r = m_deviceModel->rowAt(i);
        if (!r)
            continue;
        const QString text = QStringLiteral("%1（%2 · %3）").arg(r->name, r->id, r->room);
        condDev->addItem(text, r->id);
        actDev->addItem(text, r->id);
    }
    form->addRow(QStringLiteral("条件设备"), condDev);

    auto* condMetric = new QComboBox;
    auto* condOp = new QComboBox;
    condOp->addItems({QStringLiteral(">"), QStringLiteral(">="), QStringLiteral("<"),
                      QStringLiteral("<="), QStringLiteral("==")});
    auto* condValue = new QDoubleSpinBox;
    condValue->setRange(-100000, 100000);
    condValue->setDecimals(1);
    condValue->setValue(28);
    form->addRow(QStringLiteral("指标"), condMetric);
    form->addRow(QStringLiteral("比较"), condOp);
    form->addRow(QStringLiteral("阈值"), condValue);

    auto* actKind = new QComboBox;
    auto* actValue = new QDoubleSpinBox;
    actValue->setRange(-100000, 100000);
    actValue->setDecimals(1);
    actValue->setValue(24);
    form->addRow(QStringLiteral("动作设备"), actDev);
    form->addRow(QStringLiteral("动作"), actKind);
    form->addRow(QStringLiteral("设定值"), actValue);

    auto* cooldown = new QSpinBox;
    cooldown->setRange(0, 3600);
    cooldown->setValue(120);
    cooldown->setSuffix(QStringLiteral(" 秒"));
    form->addRow(QStringLiteral("冷却"), cooldown);

    const QString condType = [&]() {
        const int row = m_deviceModel->rowOf(condDev->currentData().toString());
        return row >= 0 ? m_deviceModel->rowAt(row)->devType : QString();
    }();

    auto refreshMetrics = [&](const QString& devType) {
        condMetric->clear();
        for (const QString& m : metricsFor(devType))
            condMetric->addItem(RulesEngine::metricLabel(m), m);
    };
    refreshMetrics(condType);

    auto refreshActions = [&](const QString& devType) {
        actKind->clear();
        const sh::DeviceSpec* spec = sh::specOf(devType);
        if (spec && spec->switchable) {
            actKind->addItem(QStringLiteral("开机"), QStringLiteral("on"));
            actKind->addItem(QStringLiteral("关机"), QStringLiteral("off"));
        }
        if (devType == QLatin1String("lock")) {
            actKind->addItem(QStringLiteral("上锁"), QStringLiteral("lock"));
            actKind->addItem(QStringLiteral("开锁"), QStringLiteral("unlock"));
        }
        if (spec && spec->adjustable) {
            actKind->addItem(QStringLiteral("设定：%1").arg(spec->sliderLabel),
                             QStringLiteral("value"));
            actValue->setRange(spec->min, spec->max);
            actValue->setValue(spec->base);
        }
        actValue->setEnabled(actKind->currentData().toString() == QLatin1String("value"));
    };
    refreshActions(actDev->currentData().toString());

    connect(condDev, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [&, condDev](int) {
                const int row = m_deviceModel->rowOf(condDev->currentData().toString());
                refreshMetrics(row >= 0 ? m_deviceModel->rowAt(row)->devType : QString());
            });
    connect(actDev, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [&, actDev](int) {
                refreshActions(actDev->currentData().toString());
            });
    connect(actKind, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [&, actKind](int) {
                actValue->setEnabled(actKind->currentData().toString() == QLatin1String("value"));
            });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    dlg.setMinimumWidth(460);
    if (dlg.exec() != QDialog::Accepted)
        return;

    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("新建规则"), QStringLiteral("规则名不能为空"));
        return;
    }
    if (condMetric->currentData().toString().isEmpty() || actKind->currentData().toString().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("新建规则"),
                             QStringLiteral("这台设备没有可用的指标或动作"));
        return;
    }

    AutomationRule rule;
    rule.name = name;
    rule.cooldownSec = cooldown->value();
    RuleCondition cond;
    cond.deviceId = condDev->currentData().toString();
    cond.metric = condMetric->currentData().toString();
    cond.op = condOp->currentText();
    cond.value = condValue->value();
    rule.conditions.append(cond);

    RuleAction act;
    act.deviceId = actDev->currentData().toString();
    const QString kind = actKind->currentData().toString();
    if (kind == QLatin1String("on")) {
        act.command = QStringLiteral("switch");
        act.params = QJsonObject{{QStringLiteral("on"), 1}};
    } else if (kind == QLatin1String("off")) {
        act.command = QStringLiteral("switch");
        act.params = QJsonObject{{QStringLiteral("on"), 0}};
    } else if (kind == QLatin1String("lock") || kind == QLatin1String("unlock")) {
        act.command = QStringLiteral("set_lock");
        act.params = QJsonObject{{QStringLiteral("locked"), kind == QLatin1String("lock") ? 1 : 0}};
    } else {
        const sh::DeviceSpec* spec = sh::specOf(
            m_deviceModel->rowAt(m_deviceModel->rowOf(act.deviceId))->devType);
        act.command = spec ? spec->sliderCmd : QString();
        act.params = QJsonObject{{QStringLiteral("value"), actValue->value()}};
    }
    rule.actions.append(act);
    m_rules->addRule(rule);
    statusBar()->showMessage(QStringLiteral("已新增规则「%1」").arg(name), 4000);
}

QVector<RuleSnapshot> MonitorWindow::ruleSnapshots() const
{
    QVector<RuleSnapshot> snaps;
    for (int row = 0; row < m_deviceModel->rowCount(); ++row) {
        const DeviceRow* r = m_deviceModel->rowAt(row);
        if (!r)
            continue;
        RuleSnapshot s;
        s.id = r->id;
        s.devType = r->devType;
        s.online = r->online;
        s.state = r->state;
        snaps.append(s);
    }
    return snaps;
}

void MonitorWindow::evaluateRules()
{
    if (!m_rules || !m_client->isConnected())
        return;
    QStringList fired;
    QVector<RuleAction> actions;
    if (m_rules->evaluate(ruleSnapshots(), &fired, &actions) <= 0)
        return;

    for (const QString& name : fired)
        raiseEvent(QStringLiteral("-"), QStringLiteral("INFO"), QStringLiteral("联动"),
                   QStringLiteral("规则「%1」条件成立").arg(name));
    for (const RuleAction& act : actions) {
        raiseEvent(act.deviceId, QStringLiteral("INFO"), QStringLiteral("联动"),
                   QStringLiteral("自动下发 %1").arg(RulesEngine::actionText(act)));
        sendControl(act.deviceId, act.command, act.params);
    }
    refreshRuleTable();
}

void MonitorWindow::buildAlarmPage()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);

    auto* bar = new QHBoxLayout;
    auto* hint = new QLabel(
        QStringLiteral("超出区间记 ERROR，进入两端余量带记 WARN；同一设备同一级别 5 分钟内只报一次"));
    hint->setStyleSheet(QStringLiteral("color:#8a6f56;"));
    bar->addWidget(hint, 1);
    auto* clearBtn = new QPushButton(QStringLiteral("清空告警记录"));
    auto* resetBtn = new QPushButton(QStringLiteral("重置阈值"));
    bar->addWidget(clearBtn);
    bar->addWidget(resetBtn);
    layout->addLayout(bar);

    layout->addWidget(new QLabel(QStringLiteral("告警区间（改完立即保存，可现场压窄区间验证分级效果）")));
    m_limitTable = new QTableWidget(0, 4);
    m_limitTable->setHorizontalHeaderLabels({QStringLiteral("类型"), QStringLiteral("下限"),
                                             QStringLiteral("上限"), QStringLiteral("警告余量")});
    m_limitTable->verticalHeader()->setVisible(false);
    m_limitTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_limitTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_limitTable->horizontalHeader()->setStretchLastSection(true);
    m_limitTable->setColumnWidth(0, 180);
    m_limitTable->setColumnWidth(1, 110);
    m_limitTable->setColumnWidth(2, 110);
    m_limitTable->setFixedHeight(292);
    layout->addWidget(m_limitTable);

    layout->addWidget(new QLabel(QStringLiteral("告警记录")));
    m_alarmTable = new QTableWidget(0, 6);
    m_alarmTable->setHorizontalHeaderLabels({QStringLiteral("时间"), QStringLiteral("级别"),
                                             QStringLiteral("设备"), QStringLiteral("指标"),
                                             QStringLiteral("当前值"), QStringLiteral("说明")});
    m_alarmTable->verticalHeader()->setVisible(false);
    m_alarmTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_alarmTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_alarmTable->setWordWrap(false);
    m_alarmTable->horizontalHeader()->setStretchLastSection(true);
    m_alarmTable->setColumnWidth(0, 80);
    m_alarmTable->setColumnWidth(1, 70);
    m_alarmTable->setColumnWidth(2, 250);
    m_alarmTable->setColumnWidth(3, 90);
    m_alarmTable->setColumnWidth(4, 90);
    layout->addWidget(m_alarmTable, 1);

    // 没有告警时用一张打盹的猫代替空表格：既是空状态说明，也算装饰
    auto* emptyBox = new QWidget;
    auto* emptyRow = new QHBoxLayout(emptyBox);
    auto* cat = new QLabel;
    cat->setPixmap(QPixmap(QStringLiteral(":/ui/empty-cat.png"))
                       .scaled(120, 120, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    emptyRow->addStretch(1);
    emptyRow->addWidget(cat);
    auto* emptyText = new QVBoxLayout;
    auto* emptyTitle = new QLabel(QStringLiteral("暂无告警，家里一切安好"));
    emptyTitle->setStyleSheet(QStringLiteral("color:#8a6f56;font-size:15px;font-weight:600;"));
    auto* emptyHint = new QLabel(QStringLiteral("阈值内安静运行，猫咪正在窗边打盹"));
    emptyHint->setStyleSheet(QStringLiteral("color:#a9977f;"));
    emptyText->addStretch(1);
    emptyText->addWidget(emptyTitle);
    emptyText->addWidget(emptyHint);
    emptyText->addStretch(1);
    emptyRow->addLayout(emptyText);
    emptyRow->addStretch(1);
    layout->addWidget(emptyBox, 1);
    m_alarmEmpty = emptyBox;
    m_alarmTable->setVisible(false);
    emptyBox->setVisible(true);

    m_alarmStat = new QLabel(QStringLiteral("WARN 0 · ERROR 0"));
    m_alarmStat->setStyleSheet(QStringLiteral("color:#5f6368;"));
    layout->addWidget(m_alarmStat);

    // 阈值表格：每类设备一行，下限/上限/余量都能直接改
    const QVector<sh::DeviceSpec>& specs = sh::deviceSpecs();
    m_limitTable->setRowCount(specs.size());
    for (int i = 0; i < specs.size(); ++i) {
        const sh::DeviceSpec& spec = specs.at(i);
        auto* nameItem = new QTableWidgetItem(QStringLiteral("%1 %2").arg(spec.label, spec.type));
        nameItem->setData(Qt::UserRole, spec.type);
        m_limitTable->setItem(i, 0, nameItem);

        const AlarmLimit limit = m_alarms->limitOf(spec.type);
        auto* lowSpin = new QDoubleSpinBox;
        lowSpin->setRange(-100000, 100000);
        lowSpin->setDecimals(1);
        lowSpin->setValue(limit.low);
        auto* highSpin = new QDoubleSpinBox;
        highSpin->setRange(-100000, 100000);
        highSpin->setDecimals(1);
        highSpin->setValue(limit.high);
        auto* warnSpin = new QSpinBox;
        warnSpin->setRange(0, 50);
        warnSpin->setSuffix(QStringLiteral(" %"));
        warnSpin->setValue(limit.warnPct);
        m_limitTable->setCellWidget(i, 1, lowSpin);
        m_limitTable->setCellWidget(i, 2, highSpin);
        m_limitTable->setCellWidget(i, 3, warnSpin);

        const QString type = spec.type;
        auto apply = [this, type, lowSpin, highSpin, warnSpin]() {
            m_alarms->setLimit(type, lowSpin->value(), highSpin->value(), warnSpin->value());
            m_alarms->save();
            m_alarms->clearSuppression(); // 区间改了，旧的抑制状态作废
        };
        connect(lowSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                [apply](double) { apply(); });
        connect(highSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                [apply](double) { apply(); });
        connect(warnSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
                [apply](int) { apply(); });
    }

    connect(clearBtn, &QPushButton::clicked, this, [this]() {
        m_alarmTable->setRowCount(0);
        m_warnCount = 0;
        m_errorCount = 0;
        m_alarmStat->setText(QStringLiteral("WARN 0 · ERROR 0"));
        if (m_alarmEmpty) {
            m_alarmTable->setVisible(false);
            m_alarmEmpty->setVisible(true);
        }
    });
    connect(resetBtn, &QPushButton::clicked, this, [this]() {
        for (int row = 0; row < m_limitTable->rowCount(); ++row) {
            const QString type = m_limitTable->item(row, 0)->data(Qt::UserRole).toString();
            const sh::DeviceSpec* spec = sh::specOf(type);
            if (!spec)
                continue;
            auto* low = qobject_cast<QDoubleSpinBox*>(m_limitTable->cellWidget(row, 1));
            auto* high = qobject_cast<QDoubleSpinBox*>(m_limitTable->cellWidget(row, 2));
            auto* warn = qobject_cast<QSpinBox*>(m_limitTable->cellWidget(row, 3));
            if (low)
                low->setValue(spec->min);
            if (high)
                high->setValue(spec->max);
            if (warn)
                warn->setValue(10);
        }
        m_alarms->clearSuppression();
        statusBar()->showMessage(QStringLiteral("告警阈值已恢复为设备量程"), 4000);
    });

    m_tabs->addTab(page, QStringLiteral("告警中心"));
}

QVector<AlarmSample> MonitorWindow::alarmSamples() const
{
    QVector<AlarmSample> samples;
    for (int row = 0; row < m_deviceModel->rowCount(); ++row) {
        const DeviceRow* r = m_deviceModel->rowAt(row);
        if (!r)
            continue;
        AlarmSample s;
        s.id = r->id;
        s.devType = r->devType;
        s.online = r->online;
        s.state = r->state;
        samples.append(s);
    }
    return samples;
}

void MonitorWindow::addAlarmRow(const AlarmHit& hit)
{
    if (!m_alarmTable)
        return;
    while (m_alarmTable->rowCount() >= 200)
        m_alarmTable->removeRow(m_alarmTable->rowCount() - 1);

    const QString time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    const sh::DeviceSpec* spec = sh::specOf(hit.devType);
    // 有滑块名的设备用滑块名（亮度/开度…），否则用指标的通用中文名（温度/TDS…）
    const QString metric = spec && !spec->sliderLabel.isEmpty()
                               ? spec->sliderLabel
                               : RulesEngine::metricLabel(hit.metric);
    const QString value = spec ? QString::number(hit.value, 'f', spec->decimals) + spec->unit
                               : QString::number(hit.value);

    m_alarmTable->insertRow(0);
    const QStringList cells{time, hit.level, deviceLabel(hit.deviceId), metric, value, hit.detail};
    const QColor bg = hit.level == QLatin1String("ERROR") ? QColor(0xfb, 0xdc, 0xd8)
                                                          : QColor(0xff, 0xe9, 0xc7);
    for (int col = 0; col < cells.size(); ++col) {
        auto* item = new QTableWidgetItem(cells.at(col));
        item->setBackground(bg);
        m_alarmTable->setItem(0, col, item);
    }
    m_alarmTable->resizeRowsToContents();
    if (m_alarmEmpty) {
        m_alarmEmpty->setVisible(false);
        m_alarmTable->setVisible(true);
    }
}

void MonitorWindow::evaluateAlarms()
{
    QVector<AlarmHit> hits;
    if (m_alarms->check(alarmSamples(), &hits) <= 0)
        return;
    for (const AlarmHit& hit : hits) {
        // 告警同时写进事件页，和离线、超时、命令失败放在同一条时间线上看
        raiseEvent(hit.deviceId, hit.level, QStringLiteral("阈值"), hit.detail);
        addAlarmRow(hit);
        if (hit.level == QLatin1String("ERROR"))
            ++m_errorCount;
        else
            ++m_warnCount;
    }
    m_alarmStat->setText(QStringLiteral("WARN %1 · ERROR %2（记录上限 200 条）")
                             .arg(m_warnCount)
                             .arg(m_errorCount));
}

void MonitorWindow::onToggleConnect()
{
    if (m_client->isConnected()) {
        m_client->disconnectFrom();
        return;
    }
    if (m_hostEdit->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("连接"), QStringLiteral("请填写主机地址"));
        return;
    }
    m_client->connectTo(m_hostEdit->text().trimmed(), quint16(m_portSpin->value()));
}

void MonitorWindow::setConnectedUi(bool connected)
{
    m_connectBtn->setText(connected ? QStringLiteral("断开") : QStringLiteral("连接"));
    m_hostEdit->setEnabled(!connected);
    m_portSpin->setEnabled(!connected);
}

void MonitorWindow::onConnected()
{
    setConnectedUi(true);
    raiseEvent(QStringLiteral("-"), QStringLiteral("INFO"), QStringLiteral("连接"),
               QStringLiteral("已连接设备模拟器"));
}

void MonitorWindow::onDisconnected()
{
    setConnectedUi(false);
    const int offline = m_deviceModel->markAllOffline();
    if (offline > 0)
        raiseEvent(QStringLiteral("-"), QStringLiteral("WARN"), QStringLiteral("断线"),
                   QStringLiteral("%1 台设备转为离线").arg(offline));
    if (m_floorPlan)
        m_floorPlan->syncFromModel(m_deviceModel);
    updateStats();
}

void MonitorWindow::onStateChanged(const QString& text)
{
    statusBar()->showMessage(text);
}

void MonitorWindow::onReconnectScheduled(int delayMs)
{
    statusBar()->showMessage(QStringLiteral("连接断开，%1 ms 后自动重连").arg(delayMs), 3000);
}

void MonitorWindow::onFrame(const sh::Msg& msg, const QString& raw)
{
    ++m_rxCount;

    switch (msg.type) {
    case sh::MsgType::Register:
        m_deviceModel->upsertRegister(msg);
        m_db->upsertDevice(msg);
        raiseEvent(msg.deviceId, QStringLiteral("INFO"), QStringLiteral("注册"),
                   QStringLiteral("%1（%2）上线")
                       .arg(msg.payload.value(QStringLiteral("name")).toString(),
                            sh::devTypeName(
                                msg.payload.value(QStringLiteral("dev_type")).toString())));
        appendFrameLog(QStringLiteral("↓"), msg, raw);
        selectFirstIfNone();
        if (m_floorPlan)
            m_floorPlan->syncFromModel(m_deviceModel);
        break;

    case sh::MsgType::Telemetry: {
        const int srcRow = m_deviceModel->rowOf(msg.deviceId);
        const QString devType =
            srcRow >= 0 ? m_deviceModel->rowAt(srcRow)->devType : QString();
        const double metric = msg.payload.value(sh::devTypeMetric(devType)).toDouble();

        m_deviceModel->applyTelemetry(msg);
        m_db->insertTelemetry(msg.deviceId, msg.seq, msg.ts, metric, msg.payload);

        if (m_chart && m_chart->deviceId() == msg.deviceId)
            m_chart->appendPoint(msg.ts, metric);

        if (msg.deviceId == selectedDeviceId()) {
            if (const DeviceRow* r = m_deviceModel->rowAt(m_deviceModel->rowOf(msg.deviceId))) {
                m_lblValue->setText(r->valueText);
                m_lblLast->setText(timeOf(r->lastTs));
                m_lblOnline->setText(QStringLiteral("在线"));
            }
        }
        if (m_floorPlan) {
            if (const DeviceRow* r = m_deviceModel->rowAt(m_deviceModel->rowOf(msg.deviceId)))
                m_floorPlan->updateDevice(*r);
        }
        // 每来一帧遥测就跑一遍规则，条件成立时自动下发动作
        evaluateRules();
        // 同一帧再做一次阈值判定，越界/接近边界写告警
        evaluateAlarms();
        appendFrameLog(QStringLiteral("↓"), msg, raw);
        break;
    }

    case sh::MsgType::Heartbeat:
        m_deviceModel->markOnline(msg.deviceId, msg.ts);
        if (m_floorPlan) {
            if (const DeviceRow* r = m_deviceModel->rowAt(m_deviceModel->rowOf(msg.deviceId)))
                m_floorPlan->updateDevice(*r);
        }
        appendFrameLog(QStringLiteral("↓"), msg, raw);
        break;

    case sh::MsgType::Ack: {
        const int code = msg.payload.value(QStringLiteral("code")).toInt();
        const QString message = msg.payload.value(QStringLiteral("message")).toString();
        resolvePending(msg.seq, code, message);
        appendFrameLog(QStringLiteral("↓"), msg, raw);
        if (msg.deviceId == selectedDeviceId() && m_detailHasDevice) {
            m_lblAck->setText(QStringLiteral("命令结果：%1（seq=%2）")
                                  .arg(code == 0 ? QStringLiteral("成功")
                                                 : QStringLiteral("失败 %1").arg(message))
                                  .arg(msg.seq));
            if (const DeviceRow* r = m_deviceModel->rowAt(m_deviceModel->rowOf(msg.deviceId)))
                m_lblValue->setText(r->valueText);
        }
        if (m_floorPlan) {
            if (const DeviceRow* r = m_deviceModel->rowAt(m_deviceModel->rowOf(msg.deviceId)))
                m_floorPlan->updateDevice(*r);
        }
        break;
    }

    case sh::MsgType::Error: {
        ++m_errCount;
        const int code = msg.payload.value(QStringLiteral("code")).toInt();
        const QString detail = msg.payload.value(QStringLiteral("detail")).toString();
        raiseEvent(msg.deviceId, QStringLiteral("ERROR"), QStringLiteral("错误码"),
                   QStringLiteral("code=%1 %2").arg(code).arg(detail));
        appendFrameLog(QStringLiteral("↓"), msg, raw);
        break;
    }

    default:
        appendFrameLog(QStringLiteral("↓"), msg, raw);
        break;
    }
    updateStats();
}

void MonitorWindow::resolvePending(qint64 seq, int code, const QString& message)
{
    auto it = m_pending.find(seq);
    if (it == m_pending.end())
        return;

    const PendingCmd cmd = *it;
    m_pending.erase(it);

    const qint64 rtt = QDateTime::currentMSecsSinceEpoch() - cmd.sentTs;
    m_rttSum += rtt;
    ++m_rttCount;

    const QString result = code == 0 ? QStringLiteral("成功")
                                     : QStringLiteral("失败:%1").arg(sh::errText(code));
    m_db->insertCommand(cmd.deviceId, seq, cmd.sentTs, cmd.command, code, result, int(rtt));

    if (code != 0) {
        ++m_errCount;
        raiseEvent(cmd.deviceId, code == int(sh::ErrCode::DeviceBusy) ? QStringLiteral("WARN")
                                                                     : QStringLiteral("ERROR"),
                   QStringLiteral("命令失败"),
                   QStringLiteral("%1：%2").arg(cmd.command, message));
    }

    if (cmd.batch) {
        if (code == 0)
            ++m_batchOk;
        else
            ++m_batchFail;
        ++m_batchDone;
        updateBatchProgress();
    }
}

void MonitorWindow::onFrameSent(const QString& raw)
{
    ++m_txCount;
    appendPlainLog(QStringLiteral("%1  ↑ %2").arg(nowText(), raw));
    writeRecord(QStringLiteral("↑"), raw);
    updateStats();
}

void MonitorWindow::onClientLog(const QString& text)
{
    appendPlainLog(QStringLiteral("%1  %2").arg(nowText(), text));
}

void MonitorWindow::appendFrameLog(const QString& arrow, const sh::Msg& msg,
                                   const QString& raw)
{
    const bool isTraffic = msg.type == sh::MsgType::Telemetry
                           || msg.type == sh::MsgType::Heartbeat;
    if (m_onlyCmdCheck->isChecked() && isTraffic)
        return;

    appendPlainLog(QStringLiteral("%1  %2 %3 %4  %5")
                       .arg(nowText(), arrow, msg.typeText, msg.deviceId, raw));
    writeRecord(arrow, raw);
}

void MonitorWindow::appendPlainLog(const QString& text)
{
    m_logView->appendPlainText(text);
}

void MonitorWindow::raiseEvent(const QString& deviceId, const QString& level,
                               const QString& kind, const QString& detail)
{
    const qint64 ts = QDateTime::currentMSecsSinceEpoch();
    m_eventModel->addEvent(deviceId, level, kind, detail, ts);
    m_db->insertEvent(deviceId, ts, level, kind, detail);
}

QString MonitorWindow::selectedDeviceId() const
{
    const QModelIndex idx = m_deviceTable->currentIndex();
    if (!idx.isValid())
        return {};
    const QModelIndex src = m_proxy->mapToSource(idx);
    return m_deviceModel->idAt(src.row());
}

void MonitorWindow::onDeviceSelectionChanged()
{
    const QString id = selectedDeviceId();
    if (id.isEmpty()) {
        m_detailHasDevice = false;
        // 没选中设备时右侧不该留着上一台设备的滑块和按钮
        m_lblId->setText(QStringLiteral("-"));
        m_lblType->setText(QStringLiteral("-"));
        m_lblOnline->setText(QStringLiteral("-"));
        m_lblLast->setText(QStringLiteral("-"));
        m_lblValue->setText(QStringLiteral("-"));
        if (m_adjustBox)
            m_adjustBox->setVisible(false);
        m_onBtn->setVisible(false);
        m_offBtn->setVisible(false);
        if (m_floorPlan)
            m_floorPlan->setSelectedDevice(QString());
        return;
    }
    const DeviceRow* row = m_deviceModel->rowAt(m_deviceModel->rowOf(id));
    if (!row)
        return;

    m_detailHasDevice = true;
    refreshDetail(*row);
    m_chart->resetFor(id, row->devType);
    m_chart->setPoints(m_db->recentTelemetry(id, 120));
    if (m_floorPlan)
        m_floorPlan->setSelectedDevice(id);
}

void MonitorWindow::selectFirstIfNone()
{
    // 首个设备注册进来时自动选中，避免右侧详情/曲线一直空白。
    if (m_deviceTable->currentIndex().isValid())
        return;
    if (m_proxy->rowCount() <= 0)
        return;
    m_deviceTable->selectRow(0);
}

void MonitorWindow::selectDeviceInTable(const QString& id)
{
    for (int row = 0; row < m_proxy->rowCount(); ++row) {
        const QModelIndex src = m_proxy->mapToSource(m_proxy->index(row, 0));
        if (m_deviceModel->idAt(src.row()) == id) {
            m_deviceTable->selectRow(row);
            return;
        }
    }
}

void MonitorWindow::showDevicePopup(const QString& id)
{
    const int srcRow = m_deviceModel->rowOf(id);
    const DeviceRow* row = srcRow >= 0 ? m_deviceModel->rowAt(srcRow) : nullptr;
    if (!row)
        return;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("设备状态 · %1").arg(row->name));
    auto* layout = new QVBoxLayout(&dlg);
    if (!m_popupShotPath.isEmpty()) {
        const QString shotPath = m_popupShotPath;
        QTimer::singleShot(600, &dlg, [&dlg, shotPath]() {
            const bool ok = dlg.grab().save(shotPath);
            qInfo() << "popup shot:" << shotPath << (ok ? "ok" : "failed");
            dlg.accept();
        });
    }

    auto* form = new QFormLayout;
    form->addRow(QStringLiteral("设备ID"), new QLabel(row->id));
    form->addRow(QStringLiteral("名称"), new QLabel(row->name));
    form->addRow(QStringLiteral("类型"), new QLabel(sh::devTypeName(row->devType)));
    form->addRow(QStringLiteral("所在房间"), new QLabel(row->room));
    auto* onlineLabel = new QLabel(row->online ? QStringLiteral("在线")
                                               : QStringLiteral("离线"));
    onlineLabel->setStyleSheet(row->online ? QStringLiteral("color:#c25b3a;font-weight:600;")
                                           : QStringLiteral("color:#9c8d7c;font-weight:600;"));
    form->addRow(QStringLiteral("状态"), onlineLabel);
    form->addRow(QStringLiteral("最后上报"), new QLabel(timeOf(row->lastTs)));
    form->addRow(QStringLiteral("当前值"),
                 new QLabel(row->valueText.isEmpty() ? QStringLiteral("-") : row->valueText));
    form->addRow(QStringLiteral("上报次数"), new QLabel(QString::number(row->reportCount)));
    layout->addLayout(form);

    auto* hint = new QLabel(QStringLiteral("需要调节时点「打开详情」，在「详情与控制」页拖动滑块或开关设备。"));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#8a6f56;"));
    layout->addWidget(hint);

    auto* btnRow = new QHBoxLayout;
    auto* openBtn = new QPushButton(QStringLiteral("打开详情"));
    auto* readBtn = new QPushButton(QStringLiteral("读取状态"));
    auto* closeBtn = new QPushButton(QStringLiteral("关闭"));
    btnRow->addWidget(openBtn);
    btnRow->addWidget(readBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(openBtn, &QPushButton::clicked, &dlg, [&dlg]() { dlg.accept(); });
    connect(readBtn, &QPushButton::clicked, this, [this, id, onlineLabel]() {
        sendControl(id, QStringLiteral("get_state"), QJsonObject{});
        onlineLabel->setText(QStringLiteral("已下发读取，等回应答"));
    });
    connect(&dlg, &QDialog::accepted, this, [this, id]() {
        selectDeviceInTable(id);
        // 「详情与控制」是第二个页签
        if (m_tabs->count() > 1)
            m_tabs->setCurrentIndex(1);
    });

    dlg.exec();
}

void MonitorWindow::openBatchDialog(bool demo, const QString& shotPath)
{
    QSet<QString> selectedIds;
    if (m_deviceTable->selectionModel()) {
        for (const QModelIndex& idx : m_deviceTable->selectionModel()->selectedRows(0))
            selectedIds.insert(m_deviceModel->idAt(m_proxy->mapToSource(idx).row()));
    }

    QVector<BatchDialog::Item> items;
    for (int r = 0; r < m_deviceModel->rowCount(); ++r) {
        const DeviceRow* row = m_deviceModel->rowAt(r);
        if (!row)
            continue;
        const sh::DeviceSpec* spec = sh::specOf(row->devType);
        BatchDialog::Item it;
        it.id = row->id;
        it.name = row->name;
        it.room = row->room;
        it.typeText = sh::devTypeName(row->devType);
        it.online = row->online;
        it.switchable = spec ? spec->switchable : false;
        it.selected = selectedIds.contains(row->id);
        items.append(it);
    }

    auto* dlg = new BatchDialog(items, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    m_batchDlg = dlg;
    connect(dlg, &BatchDialog::runBatch, this, &MonitorWindow::startBatch);
    connect(dlg, &QDialog::finished, this, [this]() { m_batchDlg = nullptr; });

    if (demo) {
        dlg->show();
        QTimer::singleShot(1200, dlg, [dlg]() { dlg->presetRoomScope(QStringLiteral("客厅")); });
        QTimer::singleShot(2600, dlg, [dlg]() { dlg->triggerRun(); });
        if (!shotPath.isEmpty()) {
            QTimer::singleShot(8500, dlg, [dlg, shotPath]() {
                const bool ok = dlg->grab().save(shotPath);
                qInfo() << "batch shot:" << shotPath << (ok ? "ok" : "failed");
            });
        }
    } else {
        dlg->exec();
    }
}

void MonitorWindow::startBatch(const QStringList& ids, bool on)
{
    if (!m_client->isConnected()) {
        statusBar()->showMessage(QStringLiteral("未连接设备模拟器，批量命令未发送"), 4000);
        return;
    }

    m_batchTotal = 0;
    m_batchDone = 0;
    m_batchOk = 0;
    m_batchFail = 0;
    m_batchTimeout = 0;
    m_batchSkipped = 0;

    m_batchSending = true;
    for (const QString& id : ids) {
        const int row = m_deviceModel->rowOf(id);
        const DeviceRow* device = row >= 0 ? m_deviceModel->rowAt(row) : nullptr;
        const sh::DeviceSpec* spec = device ? sh::specOf(device->devType) : nullptr;
        if (!spec || !spec->switchable) {
            ++m_batchSkipped;
            continue;
        }
        sendControl(id, QStringLiteral("switch"), QJsonObject{{QStringLiteral("on"), on ? 1 : 0}});
        ++m_batchTotal;
    }
    m_batchSending = false;

    raiseEvent(QString(), QStringLiteral("INFO"), QStringLiteral("批量控制"),
               QStringLiteral("按分组下发 %1 台统一%2，跳过 %3 台不可开关设备")
                   .arg(m_batchTotal)
                   .arg(on ? QStringLiteral("开机") : QStringLiteral("关机"))
                   .arg(m_batchSkipped));

    if (m_batchTotal == 0 && m_batchDlg)
        m_batchDlg->setProgress(0, 0, 0, 0, 0, m_batchSkipped);
    updateBatchProgress();
}

void MonitorWindow::updateBatchProgress()
{
    if (m_batchDlg)
        m_batchDlg->setProgress(m_batchDone, m_batchTotal, m_batchOk, m_batchFail,
                                m_batchTimeout, m_batchSkipped);
    if (m_batchTotal > 0 && m_batchDone >= m_batchTotal) {
        if (m_batchDlg)
            m_batchDlg->setFinished();
        statusBar()->showMessage(QStringLiteral("批量执行完成：成功 %1 · 失败 %2 · 超时 %3")
                                     .arg(m_batchOk).arg(m_batchFail).arg(m_batchTimeout),
                                 6000);
        raiseEvent(QString(), m_batchFail + m_batchTimeout > 0 ? QStringLiteral("WARN")
                                                              : QStringLiteral("INFO"),
                   QStringLiteral("批量结果"),
                   QStringLiteral("成功 %1 · 失败 %2 · 超时 %3 · 跳过 %4")
                       .arg(m_batchOk).arg(m_batchFail).arg(m_batchTimeout).arg(m_batchSkipped));
    }
}

void MonitorWindow::refreshDetail(const DeviceRow& row)
{
    m_loadingDetail = true;

    m_lblId->setText(row.id);
    m_lblType->setText(sh::devTypeName(row.devType));
    m_lblOnline->setText(row.online ? QStringLiteral("在线") : QStringLiteral("离线"));
    m_lblLast->setText(timeOf(row.lastTs));
    m_lblValue->setText(row.valueText.isEmpty() ? QStringLiteral("-") : row.valueText);
    m_lblAck->setText(QStringLiteral("命令结果：-"));

    const sh::DeviceSpec* spec = sh::specOf(row.devType);
    const bool switchable = spec && spec->switchable;
    const bool adjustable = spec && spec->adjustable;

    m_valueSlider->setEnabled(adjustable);
    if (m_adjustBox)
        m_adjustBox->setVisible(adjustable);
    m_onBtn->setEnabled(switchable);
    m_offBtn->setEnabled(switchable);
    m_readBtn->setEnabled(true);

    // 按钮文案跟着设备走：灯具才说"开灯/关灯"，洗衣机、咖啡机这些是"开机/关机"；
    // 窗帘、晾衣架、传感器这类没有开关量的设备干脆不显示这两个按钮。
    const bool isLight = row.devType == QLatin1String("light");
    m_onBtn->setText(isLight ? QStringLiteral("开灯") : QStringLiteral("开机"));
    m_offBtn->setText(isLight ? QStringLiteral("关灯") : QStringLiteral("关机"));
    m_onBtn->setVisible(switchable);
    m_offBtn->setVisible(switchable);

    if (adjustable) {
        m_valueSlider->setRange(int(spec->min), int(spec->max));
        const int v = row.state.value(spec->metricKey).toInt();
        m_valueSlider->setValue(qBound(int(spec->min), v, int(spec->max)));
        m_sliderLabel->setText(QStringLiteral("%1%2").arg(m_valueSlider->value()).arg(spec->unit));
    } else {
        m_valueSlider->setRange(0, 100);
        m_valueSlider->setValue(0);
        m_sliderLabel->setText(QStringLiteral("-"));
    }

    m_loadingDetail = false;
}

void MonitorWindow::onSliderValueChanged(int value)
{
    if (m_loadingDetail)
        return;
    const QString id = selectedDeviceId();
    const DeviceRow* row = id.isEmpty() ? nullptr : m_deviceModel->rowAt(m_deviceModel->rowOf(id));
    const sh::DeviceSpec* spec = row ? sh::specOf(row->devType) : nullptr;
    m_sliderLabel->setText(spec ? QStringLiteral("%1%2").arg(value).arg(spec->unit)
                                : QString::number(value));
}

void MonitorWindow::onSliderReleased()
{
    if (m_loadingDetail || !m_detailHasDevice)
        return;
    const QString id = selectedDeviceId();
    const DeviceRow* row = m_deviceModel->rowAt(m_deviceModel->rowOf(id));
    const sh::DeviceSpec* spec = row ? sh::specOf(row->devType) : nullptr;
    if (!spec || !spec->adjustable)
        return;

    sendControl(id, spec->sliderCmd,
                QJsonObject{{QStringLiteral("value"), m_valueSlider->value()}});
}

void MonitorWindow::onSwitchOn()
{
    if (!m_detailHasDevice)
        return;
    sendControl(selectedDeviceId(), QStringLiteral("switch"),
                QJsonObject{{QStringLiteral("on"), 1}});
}

void MonitorWindow::onSwitchOff()
{
    if (!m_detailHasDevice)
        return;
    sendControl(selectedDeviceId(), QStringLiteral("switch"),
                QJsonObject{{QStringLiteral("on"), 0}});
}

void MonitorWindow::onReadState()
{
    if (!m_detailHasDevice)
        return;
    sendControl(selectedDeviceId(), QStringLiteral("get_state"), QJsonObject{});
}

void MonitorWindow::sendControl(const QString& deviceId, const QString& command,
                                const QJsonObject& params)
{
    if (!m_client->isConnected()) {
        statusBar()->showMessage(QStringLiteral("未连接设备模拟器，命令未发送"), 4000);
        return;
    }
    if (deviceId.isEmpty())
        return;

    const qint64 seq = ++m_outSeq;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    PendingCmd pending;
    pending.deviceId = deviceId;
    pending.command = command;
    pending.sentTs = now;
    pending.batch = m_batchSending;
    m_pending.insert(seq, pending);

    m_client->sendMsg(sh::makeControl(deviceId, seq, now, command, params));

    QTimer::singleShot(3000, this, [this, seq]() {
        auto it = m_pending.find(seq);
        if (it == m_pending.end())
            return;
        const PendingCmd cmd = *it;
        m_pending.erase(it);

        ++m_errCount;
        m_db->insertCommand(cmd.deviceId, seq, cmd.sentTs, cmd.command,
                            int(sh::ErrCode::Timeout), QStringLiteral("超时无应答"), -1);
        raiseEvent(cmd.deviceId, QStringLiteral("ERROR"), QStringLiteral("超时"),
                   QStringLiteral("命令 %1 3 秒内无应答").arg(cmd.command));
        if (cmd.batch) {
            ++m_batchTimeout;
            ++m_batchDone;
            updateBatchProgress();
        }
        if (m_detailHasDevice)
            m_lblAck->setText(QStringLiteral("命令结果：超时无应答（seq=%1）").arg(seq));
        updateStats();
    });

    updateStats();
}

void MonitorWindow::onWatchdog()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int row = 0; row < m_deviceModel->rowCount(); ++row) {
        const DeviceRow* r = m_deviceModel->rowAt(row);
        if (!r || !r->online || r->lastTs <= 0)
            continue;
        if (now - r->lastTs > 10000) {
            const QString id = r->id;
            if (m_deviceModel->markOffline(id)) {
                raiseEvent(id, QStringLiteral("WARN"), QStringLiteral("离线"),
                           QStringLiteral("超过 10 秒未收到心跳或遥测"));
                if (id == selectedDeviceId())
                    m_lblOnline->setText(QStringLiteral("离线"));
                if (m_floorPlan)
                    m_floorPlan->updateDevice(*r);
            }
        }
    }
}

void MonitorWindow::updateStats()
{
    const int online = m_deviceModel->onlineCount();
    const int total = m_deviceModel->rowCount();
    m_statRx->setText(QStringLiteral("接收 %1 帧").arg(m_rxCount));
    m_statTx->setText(QStringLiteral("发送 %1 帧").arg(m_txCount));
    m_statErr->setText(QStringLiteral("异常 %1 次").arg(m_errCount));
    const QString rtt = m_rttCount > 0 ? QString::number(double(m_rttSum) / m_rttCount, 'f', 0)
                                       : QStringLiteral("-");
    m_statRtt->setText(QStringLiteral("平均往返 %1 ms").arg(rtt));
    m_statPending->setText(QStringLiteral("在途命令 %1 条").arg(m_pending.size()));
    statusBar()->showMessage(QStringLiteral("在线设备 %1 / %2 · 数据库 %3")
                                 .arg(online)
                                 .arg(total)
                                 .arg(m_db->path()));
}

void MonitorWindow::onExportCsv()
{
    const QString defaultName = QDir::homePath() + QStringLiteral("/telemetry.csv");
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出遥测数据"),
                                                      defaultName,
                                                      QStringLiteral("CSV (*.csv)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!m_db->exportCsv(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), error);
        return;
    }
    statusBar()->showMessage(QStringLiteral("已导出 %1 条遥测记录").arg(m_db->telemetryCount()),
                             5000);
}

void MonitorWindow::onToggleRecord()
{
    if (m_recordFile) {
        m_recordFile->flush();
        m_recordFile->close();
        delete m_recordFile;
        m_recordFile = nullptr;
        m_recordBtn->setText(QStringLiteral("开始录制"));
        appendPlainLog(QStringLiteral("%1  ■ 录制已停止").arg(nowText()));
        return;
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                        + QStringLiteral("/records");
    QDir().mkpath(dir);
    const QString name = QStringLiteral("rec-%1.jsonl")
                             .arg(QDateTime::currentDateTime().toString(
                                 QStringLiteral("yyyyMMdd-HHmmss")));
    m_recordFile = new QFile(dir + QLatin1Char('/') + name);
    if (!m_recordFile->open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("录制"), m_recordFile->errorString());
        delete m_recordFile;
        m_recordFile = nullptr;
        m_recordBtn->setChecked(false);
        return;
    }
    m_recordBtn->setText(QStringLiteral("停止录制"));
    appendPlainLog(QStringLiteral("%1  ● 开始录制：%2").arg(nowText(), name));
}

void MonitorWindow::writeRecord(const QString& direction, const QString& raw)
{
    if (!m_recordFile || !m_recordFile->isOpen())
        return;
    const QString line = QStringLiteral("%1 %2 %3\n")
                             .arg(QDateTime::currentDateTime().toString(
                                 Qt::ISODateWithMs),
                                  direction, raw);
    m_recordFile->write(line.toUtf8());
}

void MonitorWindow::onInsertTemplate()
{
    const QString id = selectedDeviceId().isEmpty() ? QStringLiteral("light-01")
                                                   : selectedDeviceId();
    const sh::Msg msg = sh::makeControl(id, m_outSeq + 1, QDateTime::currentMSecsSinceEpoch(),
                                        QStringLiteral("set_brightness"),
                                        QJsonObject{{QStringLiteral("value"), 60}});
    m_manualEdit->setPlainText(QString::fromUtf8(sh::toFrame(msg)).trimmed());
}

void MonitorWindow::onSendManual()
{
    const QString text = m_manualEdit->toPlainText().trimmed();
    if (text.isEmpty())
        return;

    sh::Msg msg;
    QString error;
    if (!sh::parseFrame(text.toUtf8(), &msg, &error)) {
        QMessageBox::warning(this, QStringLiteral("报文不合法"),
                             QStringLiteral("%1\n\n可以故意发一条缺字段的报文，观察设备端如何回复 error。")
                                 .arg(error));
        return;
    }
    m_client->sendMsg(msg);
}