#include "sim/simwindow.h"

#include "common/bannerwidget.h"
#include "sim/devicemanager.h"
#include "sim/simdevice.h"
#include "sim/simserver.h"

#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QTableWidgetItem* readOnlyItem(const QString& text)
{
    auto* item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

} // namespace

SimWindow::SimWindow(DeviceManager* manager, SimServer* server, QWidget* parent)
    : QMainWindow(parent), m_manager(manager), m_server(server)
{
    setWindowTitle(QStringLiteral("智能家居设备模拟器 - 设备端"));
    resize(1080, 720);
    buildUi();

    connect(m_manager, &DeviceManager::deviceListChanged, this, &SimWindow::rebuildTable);
    connect(m_manager, &DeviceManager::deviceAdded, this, [this](SimDevice* dev) {
        connect(dev, &SimDevice::logMessage, this, &SimWindow::appendLog);
    });
    // main 里提前建好的设备不会触发 deviceAdded，这里补接一次，否则启动后日志区是空的。
    for (SimDevice* dev : m_manager->devices()) {
        connect(dev, &SimDevice::logMessage, this, &SimWindow::appendLog,
                Qt::UniqueConnection);
    }
    connect(m_server, &SimServer::logMessage, this, &SimWindow::appendLog);
    connect(m_server, &SimServer::clientCountChanged, this, [this](int n) {
        m_statusLabel->setText(QStringLiteral("已连接监控端：%1 台客户端 · 虚拟设备 %2 台")
                                   .arg(n)
                                   .arg(m_manager->count()));
    });
    connect(m_server, &SimServer::listeningChanged, this, [this](bool listening) {
        m_serverBtn->setText(listening ? QStringLiteral("停止监听") : QStringLiteral("启动监听"));
        m_portBox->setEnabled(!listening);
    });

    // 界面构建时若服务端已在监听（main 里已启动），把按钮状态同步过来。
    m_serverBtn->setText(m_server->isListening() ? QStringLiteral("停止监听")
                                                 : QStringLiteral("启动监听"));
    m_portBox->setEnabled(!m_server->isListening());

    auto* tick = new QTimer(this);
    tick->setInterval(1000);
    connect(tick, &QTimer::timeout, this, &SimWindow::updateLiveCells);
    tick->start();

    if (m_manager->count() == 0)
        m_manager->seedDefaults();
    rebuildTable();
}

void SimWindow::buildUi()
{
    auto* central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralRoot"));
    auto* root = new QVBoxLayout(central);
    root->addWidget(new sh::BannerWidget(QStringLiteral(":/ui/home-banner.jpg"), 58));

    // 顶部：端口与全局操作
    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel(QStringLiteral("监听端口")));
    m_portBox = new QSpinBox;
    m_portBox->setRange(1024, 65535);
    m_portBox->setValue(9527);
    top->addWidget(m_portBox);

    m_serverBtn = new QPushButton(QStringLiteral("启动监听"));
    top->addWidget(m_serverBtn);

    m_statusLabel = new QLabel(QStringLiteral("已连接监控端：0 台客户端 · 虚拟设备 0 台"));
    top->addSpacing(12);
    top->addWidget(m_statusLabel, 1);

    auto* seedBtn = new QPushButton(QStringLiteral("补齐示例设备"));
    seedBtn->setToolTip(QStringLiteral("按示例清单补齐 8 台设备，覆盖灯具/窗帘/空调/插座/风扇/门锁/传感器七种类型"));
    auto* kickBtn = new QPushButton(QStringLiteral("模拟断线"));
    kickBtn->setToolTip(QStringLiteral("强制断开所有已连接的监控端，用于演示断线与重连"));
    top->addWidget(seedBtn);
    top->addWidget(kickBtn);
    root->addLayout(top);

    auto* splitter = new QSplitter(Qt::Horizontal);

    m_table = new QTableWidget(0, 8);
    m_table->setHorizontalHeaderLabels({QStringLiteral("设备ID"), QStringLiteral("类型"),
                                        QStringLiteral("名称"), QStringLiteral("房间"),
                                        QStringLiteral("在线"), QStringLiteral("周期(s)"),
                                        QStringLiteral("应答模式"), QStringLiteral("最近值")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setColumnWidth(0, 110);
    splitter->addWidget(m_table);

    // 右侧：设备属性编辑
    auto* formBox = new QGroupBox(QStringLiteral("设备属性"));
    auto* form = new QFormLayout(formBox);
    m_idEdit = new QLineEdit;
    m_idEdit->setPlaceholderText(QStringLiteral("如 light-02"));
    m_nameEdit = new QLineEdit;
    m_roomEdit = new QLineEdit;
    m_typeBox = new QComboBox;
    for (const QString& t : DeviceManager::supportedTypes())
        m_typeBox->addItem(DeviceManager::typeLabel(t), t);

    m_intervalBox = new QSpinBox;
    m_intervalBox->setRange(1, 60);
    m_intervalBox->setSuffix(QStringLiteral(" s"));
    m_intervalBox->setValue(2);

    m_patternBox = new QComboBox;
    m_patternBox->addItem(QStringLiteral("固定值"), int(SimDevice::Pattern::Fixed));
    m_patternBox->addItem(QStringLiteral("随机波动"), int(SimDevice::Pattern::Random));
    m_patternBox->addItem(QStringLiteral("正弦曲线"), int(SimDevice::Pattern::Sine));
    m_patternBox->addItem(QStringLiteral("线性递增"), int(SimDevice::Pattern::Rising));

    m_ackBox = new QComboBox;
    m_ackBox->addItem(QStringLiteral("正常应答"), int(SimDevice::AckMode::Ok));
    m_ackBox->addItem(QStringLiteral("应答失败(NAK)"), int(SimDevice::AckMode::Nak));
    m_ackBox->addItem(QStringLiteral("不应答(测超时)"), int(SimDevice::AckMode::Silent));

    m_delayBox = new QSpinBox;
    m_delayBox->setRange(0, 5000);
    m_delayBox->setSuffix(QStringLiteral(" ms"));
    m_delayBox->setValue(200);

    form->addRow(QStringLiteral("设备ID"), m_idEdit);
    form->addRow(QStringLiteral("名称"), m_nameEdit);
    form->addRow(QStringLiteral("房间"), m_roomEdit);
    form->addRow(QStringLiteral("类型"), m_typeBox);
    form->addRow(QStringLiteral("上报周期"), m_intervalBox);
    form->addRow(QStringLiteral("数据规则"), m_patternBox);
    form->addRow(QStringLiteral("应答模式"), m_ackBox);
    form->addRow(QStringLiteral("应答延迟"), m_delayBox);

    auto* btnRow1 = new QHBoxLayout;
    auto* addBtn = new QPushButton(QStringLiteral("新增设备"));
    auto* removeBtn = new QPushButton(QStringLiteral("删除设备"));
    btnRow1->addWidget(addBtn);
    btnRow1->addWidget(removeBtn);

    auto* btnRow2 = new QHBoxLayout;
    auto* applyBtn = new QPushButton(QStringLiteral("应用修改"));
    m_onlineBtn = new QPushButton(QStringLiteral("上线 / 下线"));
    btnRow2->addWidget(applyBtn);
    btnRow2->addWidget(m_onlineBtn);

    form->addRow(btnRow1);
    form->addRow(btnRow2);
    splitter->addWidget(formBox);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    root->addWidget(splitter, 1);

    auto* logBox = new QGroupBox(QStringLiteral("通信日志（↑ 上行报文 / ↓ 下行命令）"));
    auto* logLayout = new QVBoxLayout(logBox);
    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(400);
    m_log->setStyleSheet(QStringLiteral("font-family: Consolas, monospace;"));
    logLayout->addWidget(m_log);
    root->addWidget(logBox, 1);

    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("提示：先在监控端连接，再观察报文"));

    connect(m_table, &QTableWidget::itemSelectionChanged, this, &SimWindow::onRowSelected);
    connect(addBtn, &QPushButton::clicked, this, &SimWindow::onAddClicked);
    connect(removeBtn, &QPushButton::clicked, this, &SimWindow::onRemoveClicked);
    connect(applyBtn, &QPushButton::clicked, this, &SimWindow::onApplyClicked);
    connect(m_onlineBtn, &QPushButton::clicked, this, &SimWindow::onToggleOnline);
    connect(m_serverBtn, &QPushButton::clicked, this, &SimWindow::onToggleServer);
    connect(seedBtn, &QPushButton::clicked, this, &SimWindow::onSeedClicked);
    connect(kickBtn, &QPushButton::clicked, this, &SimWindow::onKickClicked);
}

QString SimWindow::currentType() const
{
    return m_typeBox->currentData().toString();
}

SimDevice* SimWindow::selectedDevice() const
{
    const int row = m_table->currentRow();
    if (row < 0)
        return nullptr;
    QTableWidgetItem* item = m_table->item(row, 0);
    if (!item)
        return nullptr;
    return m_manager->find(item->text());
}

void SimWindow::rebuildTable()
{
    const QString keepId = selectedDevice() ? selectedDevice()->deviceId() : QString();
    m_loadingRow = true;
    m_table->setRowCount(0);

    for (SimDevice* dev : m_manager->devices()) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, readOnlyItem(dev->deviceId()));
        m_table->setItem(row, 1, readOnlyItem(DeviceManager::typeLabel(dev->devType())));
        m_table->setItem(row, 2, readOnlyItem(dev->name()));
        m_table->setItem(row, 3, readOnlyItem(dev->room()));
        m_table->setItem(row, 4, readOnlyItem(QStringLiteral("-")));
        m_table->setItem(row, 5, readOnlyItem(QString::number(dev->intervalSec())));
        m_table->setItem(row, 6, readOnlyItem(QStringLiteral("-")));
        m_table->setItem(row, 7, readOnlyItem(QStringLiteral("-")));
    }
    m_table->resizeColumnsToContents();
    m_loadingRow = false;
    updateLiveCells();

    if (!keepId.isEmpty()) {
        for (int row = 0; row < m_table->rowCount(); ++row) {
            if (m_table->item(row, 0)->text() == keepId) {
                m_table->selectRow(row);
                break;
            }
        }
    }
}

void SimWindow::updateLiveCells()
{
    static const QStringList kAckLabels = {QStringLiteral("正常应答"), QStringLiteral("NAK"),
                                           QStringLiteral("不应答")};
    for (int row = 0; row < m_table->rowCount(); ++row) {
        QTableWidgetItem* idItem = m_table->item(row, 0);
        if (!idItem)
            continue;
        SimDevice* dev = m_manager->find(idItem->text());
        if (!dev)
            continue;
        m_table->item(row, 4)->setText(dev->isOnline() ? QStringLiteral("在线")
                                                       : QStringLiteral("离线"));
        m_table->item(row, 4)->setForeground(dev->isOnline() ? QColor(0x1b, 0x7f, 0x3b)
                                                             : QColor(0xb0, 0x30, 0x30));
        m_table->item(row, 5)->setText(QString::number(dev->intervalSec()));
        m_table->item(row, 6)->setText(kAckLabels.value(int(dev->ackMode()),
                                                        QStringLiteral("-")));
        m_table->item(row, 7)->setText(dev->stateText());
    }
    m_statusLabel->setText(QStringLiteral("已连接监控端：%1 台客户端 · 虚拟设备 %2 台")
                               .arg(m_server->clientCount())
                               .arg(m_manager->count()));
}

void SimWindow::fillFormFrom(SimDevice* dev)
{
    if (!dev)
        return;
    m_loadingRow = true;
    m_idEdit->setText(dev->deviceId());
    m_idEdit->setEnabled(false);
    m_nameEdit->setText(dev->name());
    m_roomEdit->setText(dev->room());
    m_typeBox->setCurrentIndex(qMax(0, m_typeBox->findData(dev->devType())));
    m_typeBox->setEnabled(false);
    m_intervalBox->setValue(dev->intervalSec());
    m_patternBox->setCurrentIndex(qMax(0, m_patternBox->findData(int(dev->pattern()))));
    m_ackBox->setCurrentIndex(qMax(0, m_ackBox->findData(int(dev->ackMode()))));
    m_delayBox->setValue(dev->delayMs());
    m_loadingRow = false;
}

void SimWindow::onRowSelected()
{
    if (m_loadingRow)
        return;
    SimDevice* dev = selectedDevice();
    if (!dev)
        return;
    fillFormFrom(dev);
}

void SimWindow::onAddClicked()
{
    const QString id = m_idEdit->text().trimmed();
    const QString name = m_nameEdit->text().trimmed();
    const QString room = m_roomEdit->text().trimmed();

    if (id.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("新增失败"), QStringLiteral("请先填写设备ID"));
        return;
    }
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("新增失败"), QStringLiteral("请先填写设备名称"));
        return;
    }
    if (m_manager->find(id)) {
        QMessageBox::warning(this, QStringLiteral("新增失败"),
                             QStringLiteral("设备ID %1 已存在").arg(id));
        return;
    }

    SimDevice* dev = m_manager->add(id, currentType(), name, room);
    if (!dev)
        return;
    dev->setIntervalSec(m_intervalBox->value());
    dev->setPattern(SimDevice::Pattern(m_patternBox->currentData().toInt()));
    dev->setAckMode(SimDevice::AckMode(m_ackBox->currentData().toInt()));
    dev->setDelayMs(m_delayBox->value());
    appendLog(QStringLiteral("✚ 新增虚拟设备 %1（%2）").arg(id, DeviceManager::typeLabel(currentType())));
    rebuildTable();
}

void SimWindow::onRemoveClicked()
{
    SimDevice* dev = selectedDevice();
    if (!dev) {
        QMessageBox::information(this, QStringLiteral("删除"), QStringLiteral("请先在列表中选中设备"));
        return;
    }
    const QString id = dev->deviceId();
    if (m_manager->removeById(id))
        appendLog(QStringLiteral("✖ 已删除虚拟设备 %1").arg(id));
}

void SimWindow::onApplyClicked()
{
    SimDevice* dev = selectedDevice();
    if (!dev) {
        QMessageBox::information(this, QStringLiteral("应用修改"),
                                 QStringLiteral("请先在列表中选中设备"));
        return;
    }
    dev->setName(m_nameEdit->text().trimmed());
    dev->setRoom(m_roomEdit->text().trimmed());
    dev->setIntervalSec(m_intervalBox->value());
    dev->setPattern(SimDevice::Pattern(m_patternBox->currentData().toInt()));
    dev->setAckMode(SimDevice::AckMode(m_ackBox->currentData().toInt()));
    dev->setDelayMs(m_delayBox->value());
    appendLog(QStringLiteral("✎ 已更新 %1 的运行参数").arg(dev->deviceId()));
    updateLiveCells();
}

void SimWindow::onToggleOnline()
{
    SimDevice* dev = selectedDevice();
    if (!dev) {
        QMessageBox::information(this, QStringLiteral("上线/下线"),
                                 QStringLiteral("请先在列表中选中设备"));
        return;
    }
    dev->setOnline(!dev->isOnline());
    appendLog(QStringLiteral("%1 设备 %2").arg(dev->isOnline() ? QStringLiteral("▲ 上线")
                                                              : QStringLiteral("▼ 离线"),
                                              dev->deviceId()));
    updateLiveCells();
}

void SimWindow::onToggleServer()
{
    if (m_server->isListening()) {
        m_server->stop();
        return;
    }
    QString error;
    if (!m_server->start(quint16(m_portBox->value()), &error)) {
        QMessageBox::critical(this, QStringLiteral("监听失败"), error);
        return;
    }
    m_serverBtn->setText(QStringLiteral("停止监听"));
    m_portBox->setEnabled(false);
}

void SimWindow::onSeedClicked()
{
    const int before = m_manager->count();
    m_manager->seedDefaults();
    appendLog(QStringLiteral("✚ 示例设备批量创建：%1 → %2 台")
                  .arg(before)
                  .arg(m_manager->count()));
    rebuildTable();
}

void SimWindow::onKickClicked()
{
    m_server->kickAllClients();
}

void SimWindow::appendLog(const QString& line)
{
    const QString stamped = QStringLiteral("%1  %2")
                                .arg(QDateTime::currentDateTime().toString(
                                    QStringLiteral("HH:mm:ss.zzz")),
                                     line);
    m_log->appendPlainText(stamped);
}
