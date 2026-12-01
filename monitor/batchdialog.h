#pragma once

#include <QDialog>
#include <QStringList>
#include <QVector>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTableWidget;

// 批量控制对话框：先按范围/房间/类型圈定设备，再一次性开关，最后回填成功率。
class BatchDialog : public QDialog
{
    Q_OBJECT

public:
    struct Item {
        QString id;
        QString name;
        QString room;
        QString typeText;
        bool online = false;
        bool switchable = true;
        bool selected = false;   // 主列表里当前选中的设备，供「仅已选设备」范围使用
    };

    explicit BatchDialog(const QVector<Item>& items, QWidget* parent = nullptr);

    // 执行进度回填（done 为已完成条数，含失败与超时）
    void setProgress(int done, int total, int ok, int fail, int timeout, int skipped);
    void setFinished();

    QStringList checkedIds() const;
    bool actionIsOn() const;
    void triggerRun();   // 演示/自动化用：等价于点「开始执行」
    void presetRoomScope(const QString& room);   // 演示用：直接按某房间圈定并全选

signals:
    void runBatch(const QStringList& ids, bool on);

private:
    void applyScope();
    void setAllChecked(bool checked);

    QVector<Item> m_items;
    QTableWidget* m_table = nullptr;
    QComboBox* m_scope = nullptr;
    QComboBox* m_room = nullptr;
    QComboBox* m_type = nullptr;
    QComboBox* m_action = nullptr;
    QPushButton* m_runBtn = nullptr;
    QProgressBar* m_bar = nullptr;
    QLabel* m_stat = nullptr;
    QLabel* m_hint = nullptr;
};
