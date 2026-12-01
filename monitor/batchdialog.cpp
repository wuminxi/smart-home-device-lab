#include "monitor/batchdialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

BatchDialog::BatchDialog(const QVector<Item>& items, QWidget* parent)
    : QDialog(parent), m_items(items)
{
    setWindowTitle(QStringLiteral("批量控制 · 按分组圈选设备"));
    resize(760, 560);

    auto* root = new QVBoxLayout(this);

    auto* scopeRow = new QHBoxLayout;
    scopeRow->addWidget(new QLabel(QStringLiteral("范围")));
    m_scope = new QComboBox;
    m_scope->addItems({QStringLiteral("全部设备"), QStringLiteral("按房间"),
                       QStringLiteral("按类型"), QStringLiteral("仅已选设备")});
    scopeRow->addWidget(m_scope);
    m_room = new QComboBox;
    m_type = new QComboBox;
    m_type->addItem(QStringLiteral("（全部类型）"));
    for (const Item& it : m_items) {
        if (!it.room.isEmpty() && m_room->findText(it.room) < 0)
            m_room->addItem(it.room);
        if (!it.typeText.isEmpty() && m_type->findText(it.typeText) < 0)
            m_type->addItem(it.typeText);
    }
    scopeRow->addWidget(new QLabel(QStringLiteral("房间")));
    scopeRow->addWidget(m_room);
    scopeRow->addWidget(new QLabel(QStringLiteral("类型")));
    scopeRow->addWidget(m_type);
    scopeRow->addStretch(1);
    root->addLayout(scopeRow);

    auto* hint = new QLabel(QStringLiteral("勾选后统一开关，勾蓝的行会被跳过（不可开关的设备）"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({QStringLiteral("选择"), QStringLiteral("设备"),
                                        QStringLiteral("房间"), QStringLiteral("类型")});
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setColumnWidth(0, 64);
    m_table->setColumnWidth(1, 300);
    m_table->setColumnWidth(2, 110);
    root->addWidget(m_table, 1);

    auto* btnRow = new QHBoxLayout;
    auto* allBtn = new QPushButton(QStringLiteral("全选"));
    auto* noneBtn = new QPushButton(QStringLiteral("全不选"));
    btnRow->addWidget(allBtn);
    btnRow->addWidget(noneBtn);
    btnRow->addStretch(1);
    m_action = new QComboBox;
    m_action->addItems({QStringLiteral("统一开机"), QStringLiteral("统一关机")});
    btnRow->addWidget(new QLabel(QStringLiteral("动作")));
    btnRow->addWidget(m_action);
    m_runBtn = new QPushButton(QStringLiteral("开始执行"));
    btnRow->addWidget(m_runBtn);
    auto* closeBtn = new QPushButton(QStringLiteral("关闭"));
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    m_bar = new QProgressBar;
    m_bar->setRange(0, 1);
    m_bar->setValue(0);
    m_bar->setFormat(QStringLiteral("待执行"));
    root->addWidget(m_bar);
    m_stat = new QLabel(QStringLiteral("已选 0 台"));
    root->addWidget(m_stat);

    for (const Item& it : m_items) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        auto* check = new QTableWidgetItem;
        check->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
        check->setCheckState(Qt::Unchecked);
        check->setData(Qt::UserRole, it.id);
        m_table->setItem(row, 0, check);
        m_table->setItem(row, 1, new QTableWidgetItem(QStringLiteral("%1（%2）").arg(it.name, it.id)));
        m_table->setItem(row, 2, new QTableWidgetItem(it.room));
        auto* typeItem = new QTableWidgetItem(it.switchable ? it.typeText
                                                            : QStringLiteral("%1 · 不可开关").arg(it.typeText));
        if (!it.switchable) {
            typeItem->setFlags(Qt::NoItemFlags);
            m_table->item(row, 0)->setFlags(Qt::ItemIsEnabled);  // 不可开关的设备直接禁选
        }
        m_table->setItem(row, 3, typeItem);
    }

    const auto updateCount = [this]() {
        int checked = 0;
        for (int r = 0; r < m_table->rowCount(); ++r)
            if (m_table->item(r, 0)->checkState() == Qt::Checked)
                ++checked;
        m_stat->setText(QStringLiteral("已选 %1 台").arg(checked));
    };

    connect(m_scope, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, updateCount](int) { applyScope(); updateCount(); });
    connect(m_room, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, updateCount](int) { applyScope(); updateCount(); });
    connect(m_type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, updateCount](int) { applyScope(); updateCount(); });
    connect(allBtn, &QPushButton::clicked, this, [this, updateCount]() { setAllChecked(true); updateCount(); });
    connect(noneBtn, &QPushButton::clicked, this, [this, updateCount]() { setAllChecked(false); updateCount(); });
    connect(m_table, &QTableWidget::itemChanged, this, [updateCount](QTableWidgetItem*) { updateCount(); });
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_runBtn, &QPushButton::clicked, this, [this]() { triggerRun(); });

    applyScope();
    updateCount();
}

void BatchDialog::applyScope()
{
    const int mode = m_scope->currentIndex();
    m_room->setEnabled(mode == 1);
    m_type->setEnabled(mode == 2);
    const QString room = m_room->currentText();
    const QString type = m_type->currentText();

    for (int r = 0; r < m_table->rowCount(); ++r) {
        const Item& it = m_items.at(r);
        bool show = true;
        if (mode == 1)
            show = it.room == room;
        else if (mode == 2)
            show = type.startsWith(QStringLiteral("（")) || it.typeText == type;
        else if (mode == 3)
            show = it.selected;
        m_table->setRowHidden(r, !show);
        if (mode == 3 && show && (m_table->item(r, 0)->flags() & Qt::ItemIsUserCheckable))
            m_table->item(r, 0)->setCheckState(Qt::Checked);
    }
}

void BatchDialog::setAllChecked(bool checked)
{
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (m_table->isRowHidden(r))
            continue;
        QTableWidgetItem* item = m_table->item(r, 0);
        if (!(item->flags() & Qt::ItemIsUserCheckable))
            continue;
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
}

QStringList BatchDialog::checkedIds() const
{
    QStringList ids;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (m_table->isRowHidden(r))
            continue;
        QTableWidgetItem* item = m_table->item(r, 0);
        if (item->checkState() == Qt::Checked)
            ids << item->data(Qt::UserRole).toString();
    }
    return ids;
}

bool BatchDialog::actionIsOn() const
{
    return m_action->currentIndex() == 0;
}

void BatchDialog::triggerRun()
{
    QStringList ids = checkedIds();
    if (ids.isEmpty()) {
        m_stat->setText(QStringLiteral("至少勾选一台设备"));
        return;
    }
    m_runBtn->setEnabled(false);
    m_bar->setRange(0, ids.size());
    m_bar->setValue(0);
    m_bar->setFormat(QStringLiteral("已下发 %1 / %2").arg(0).arg(ids.size()));
    emit runBatch(ids, actionIsOn());
}

void BatchDialog::presetRoomScope(const QString& room)
{
    m_scope->setCurrentIndex(1);
    const int idx = m_room->findText(room);
    if (idx >= 0)
        m_room->setCurrentIndex(idx);
    applyScope();
    setAllChecked(true);
}

void BatchDialog::setProgress(int done, int total, int ok, int fail, int timeout, int skipped)
{
    m_bar->setRange(0, qMax(1, total));
    m_bar->setValue(done);
    m_bar->setFormat(QStringLiteral("已完成 %1 / %2").arg(done).arg(total));
    m_stat->setText(QStringLiteral("成功 %1 · 失败 %2 · 超时 %3 · 跳过 %4")
                        .arg(ok).arg(fail).arg(timeout).arg(skipped));
}

void BatchDialog::setFinished()
{
    m_runBtn->setEnabled(true);
}
