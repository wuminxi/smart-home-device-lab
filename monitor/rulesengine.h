#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

// 一条判定条件：某台设备的某个指标与阈值比较（例如 主卧温湿度.temperature > 28）
struct RuleCondition {
    QString deviceId;
    QString metric;
    QString op;      // > >= < <= ==
    double value = 0;
};

// 条件成立后下发的动作，语义与手动控制完全一致
struct RuleAction {
    QString deviceId;
    QString command;
    QJsonObject params;
};

struct AutomationRule {
    QString id;
    QString name;
    bool enabled = true;
    QVector<RuleCondition> conditions;
    QVector<RuleAction> actions;
    int cooldownSec = 120;
    qint64 lastFireTs = 0;
};

// 评估时的设备快照，避免规则引擎反过来依赖界面模型
struct RuleSnapshot {
    QString id;
    QString devType;
    bool online = false;
    QJsonObject state;
};

// 场景联动规则引擎：一堆"条件全部成立 → 下发动作"的规则，带冷却时间与 JSON 持久化。
// 界面只负责编辑与展示，是否该触发由这里判断。
class RulesEngine : public QObject
{
    Q_OBJECT

public:
    explicit RulesEngine(QObject* parent = nullptr);

    QString storagePath() const;
    void load();
    bool save() const;

    const QVector<AutomationRule>& rules() const { return m_rules; }
    void addRule(const AutomationRule& rule);
    void removeRule(const QString& id);
    void setEnabled(const QString& id, bool on);

    // 对当前设备快照跑一遍所有规则；返回触发条数，命中的动作追加到 actions
    int evaluate(const QVector<RuleSnapshot>& snapshots, QStringList* firedNames,
                 QVector<RuleAction>* actions);

    static QVector<AutomationRule> defaultRules();
    static QString metricLabel(const QString& metric);
    static QString conditionText(const RuleCondition& cond);
    static QString actionText(const RuleAction& action);

signals:
    void changed();

private:
    static bool compare(double lhs, const QString& op, double rhs);

    QVector<AutomationRule> m_rules;
};
