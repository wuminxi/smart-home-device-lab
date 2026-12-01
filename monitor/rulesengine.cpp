#include "monitor/rulesengine.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace {

QJsonObject conditionToJson(const RuleCondition& c)
{
    return QJsonObject{{QStringLiteral("device"), c.deviceId},
                       {QStringLiteral("metric"), c.metric},
                       {QStringLiteral("op"), c.op},
                       {QStringLiteral("value"), c.value}};
}

RuleCondition conditionFromJson(const QJsonObject& o)
{
    RuleCondition c;
    c.deviceId = o.value(QStringLiteral("device")).toString();
    c.metric = o.value(QStringLiteral("metric")).toString();
    c.op = o.value(QStringLiteral("op")).toString();
    c.value = o.value(QStringLiteral("value")).toDouble();
    return c;
}

QJsonObject actionToJson(const RuleAction& a)
{
    return QJsonObject{{QStringLiteral("device"), a.deviceId},
                       {QStringLiteral("command"), a.command},
                       {QStringLiteral("params"), a.params}};
}

RuleAction actionFromJson(const QJsonObject& o)
{
    RuleAction a;
    a.deviceId = o.value(QStringLiteral("device")).toString();
    a.command = o.value(QStringLiteral("command")).toString();
    a.params = o.value(QStringLiteral("params")).toObject();
    return a;
}

QJsonObject ruleToJson(const AutomationRule& r)
{
    QJsonArray conds;
    for (const RuleCondition& c : r.conditions)
        conds.append(conditionToJson(c));
    QJsonArray acts;
    for (const RuleAction& a : r.actions)
        acts.append(actionToJson(a));
    return QJsonObject{{QStringLiteral("id"), r.id},
                       {QStringLiteral("name"), r.name},
                       {QStringLiteral("enabled"), r.enabled},
                       {QStringLiteral("cooldown"), r.cooldownSec},
                       {QStringLiteral("conditions"), conds},
                       {QStringLiteral("actions"), acts}};
}

AutomationRule ruleFromJson(const QJsonObject& o)
{
    AutomationRule r;
    r.id = o.value(QStringLiteral("id")).toString();
    r.name = o.value(QStringLiteral("name")).toString();
    r.enabled = o.value(QStringLiteral("enabled")).toBool(true);
    r.cooldownSec = o.value(QStringLiteral("cooldown")).toInt(120);
    for (const QJsonValue& v : o.value(QStringLiteral("conditions")).toArray())
        r.conditions.append(conditionFromJson(v.toObject()));
    for (const QJsonValue& v : o.value(QStringLiteral("actions")).toArray())
        r.actions.append(actionFromJson(v.toObject()));
    return r;
}

} // namespace

RulesEngine::RulesEngine(QObject* parent) : QObject(parent) {}

QString RulesEngine::storagePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir + QStringLiteral("/rules.json");
}

void RulesEngine::load()
{
    QFile file(storagePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // 第一次启动没有配置文件，先铺三条示例规则，用户打开就能看到效果
        m_rules = defaultRules();
        save();
        return;
    }
    const QJsonArray arr = QJsonDocument::fromJson(file.readAll()).array();
    m_rules.clear();
    for (const QJsonValue& v : arr)
        m_rules.append(ruleFromJson(v.toObject()));
    if (m_rules.isEmpty()) {
        m_rules = defaultRules();
        save();
    }
}

bool RulesEngine::save() const
{
    const QString path = storagePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    QJsonArray arr;
    for (const AutomationRule& r : m_rules)
        arr.append(ruleToJson(r));
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    return true;
}

void RulesEngine::addRule(const AutomationRule& rule)
{
    AutomationRule r = rule;
    if (r.id.isEmpty())
        r.id = QStringLiteral("rule-") + QString::number(QDateTime::currentMSecsSinceEpoch());
    m_rules.append(r);
    save();
    emit changed();
}

void RulesEngine::removeRule(const QString& id)
{
    for (int i = 0; i < m_rules.size(); ++i) {
        if (m_rules.at(i).id == id) {
            m_rules.remove(i);
            save();
            emit changed();
            return;
        }
    }
}

void RulesEngine::setEnabled(const QString& id, bool on)
{
    for (AutomationRule& r : m_rules) {
        if (r.id == id) {
            if (r.enabled == on)
                return;
            r.enabled = on;
            save();
            emit changed();
            return;
        }
    }
}

bool RulesEngine::compare(double lhs, const QString& op, double rhs)
{
    if (op == QLatin1String(">"))
        return lhs > rhs;
    if (op == QLatin1String(">="))
        return lhs >= rhs;
    if (op == QLatin1String("<"))
        return lhs < rhs;
    if (op == QLatin1String("<="))
        return lhs <= rhs;
    if (op == QLatin1String("=="))
        return qFuzzyCompare(lhs + 1.0, rhs + 1.0);
    return false;
}

int RulesEngine::evaluate(const QVector<RuleSnapshot>& snapshots, QStringList* firedNames,
                          QVector<RuleAction>* actions)
{
    if (snapshots.isEmpty())
        return 0;

    QHash<QString, const RuleSnapshot*> byId;
    for (const RuleSnapshot& s : snapshots)
        byId.insert(s.id, &s);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    int fired = 0;
    for (AutomationRule& rule : m_rules) {
        if (!rule.enabled || rule.conditions.isEmpty())
            continue;
        if (rule.lastFireTs > 0 && now - rule.lastFireTs < qint64(rule.cooldownSec) * 1000)
            continue;

        bool allMatch = true;
        for (const RuleCondition& cond : rule.conditions) {
            const RuleSnapshot* dev = byId.value(cond.deviceId, nullptr);
            // 设备没注册、离线、或这一帧没带该指标，都当作条件不成立
            if (!dev || !dev->online || !dev->state.contains(cond.metric)) {
                allMatch = false;
                break;
            }
            if (!compare(dev->state.value(cond.metric).toDouble(), cond.op, cond.value)) {
                allMatch = false;
                break;
            }
        }
        if (!allMatch)
            continue;

        rule.lastFireTs = now;
        ++fired;
        if (firedNames)
            *firedNames << rule.name;
        if (actions) {
            for (const RuleAction& act : rule.actions)
                actions->append(act);
        }
    }
    return fired;
}

QString RulesEngine::metricLabel(const QString& metric)
{
    static const QHash<QString, QString> kLabels = {
        {QStringLiteral("power"), QStringLiteral("开关")},
        {QStringLiteral("locked"), QStringLiteral("锁状态")},
        {QStringLiteral("brightness"), QStringLiteral("亮度")},
        {QStringLiteral("position"), QStringLiteral("开度")},
        {QStringLiteral("target_temp"), QStringLiteral("设定温度")},
        {QStringLiteral("temperature"), QStringLiteral("温度")},
        {QStringLiteral("humidity"), QStringLiteral("湿度")},
        {QStringLiteral("watt"), QStringLiteral("功率")},
        {QStringLiteral("speed"), QStringLiteral("风速")},
        {QStringLiteral("battery"), QStringLiteral("电量")},
        {QStringLiteral("volume"), QStringLiteral("音量")},
        {QStringLiteral("progress"), QStringLiteral("进度")},
        {QStringLiteral("seat_temp"), QStringLiteral("座温")},
        {QStringLiteral("tds"), QStringLiteral("TDS")},
    };
    return kLabels.value(metric, metric);
}

QString RulesEngine::conditionText(const RuleCondition& cond)
{
    return QStringLiteral("%1 %2 %3 %4")
        .arg(cond.deviceId, metricLabel(cond.metric), cond.op)
        .arg(cond.value);
}

QString RulesEngine::actionText(const RuleAction& action)
{
    QString text;
    if (action.command == QLatin1String("switch"))
        text = action.params.value(QStringLiteral("on")).toInt() != 0
                   ? QStringLiteral("开机")
                   : QStringLiteral("关机");
    else if (action.command == QLatin1String("set_lock"))
        text = action.params.value(QStringLiteral("locked")).toInt() != 0
                   ? QStringLiteral("上锁")
                   : QStringLiteral("开锁");
    else
        text = QStringLiteral("设定 %1").arg(action.params.value(QStringLiteral("value")).toDouble());
    return QStringLiteral("%1 %2").arg(action.deviceId, text);
}

QVector<AutomationRule> RulesEngine::defaultRules()
{
    QVector<AutomationRule> rules;
    const qint64 stamp = QDateTime::currentMSecsSinceEpoch();

    AutomationRule hot;
    hot.id = QStringLiteral("rule-hot-%1").arg(stamp);
    hot.name = QStringLiteral("主卧过热自动制冷");
    hot.conditions.append(RuleCondition{QStringLiteral("sensor-02"), QStringLiteral("temperature"),
                                        QStringLiteral(">"), 28.0});
    hot.actions.append(RuleAction{QStringLiteral("aircon-02"), QStringLiteral("switch"),
                                  QJsonObject{{QStringLiteral("on"), 1}}});
    hot.actions.append(RuleAction{QStringLiteral("aircon-02"), QStringLiteral("set_temperature"),
                                 QJsonObject{{QStringLiteral("value"), 24}}});
    hot.cooldownSec = 180;
    rules.append(hot);

    AutomationRule cold;
    cold.id = QStringLiteral("rule-cold-%1").arg(stamp);
    cold.name = QStringLiteral("主卧过冷自动关空调");
    cold.conditions.append(RuleCondition{QStringLiteral("sensor-02"), QStringLiteral("temperature"),
                                         QStringLiteral("<"), 18.0});
    cold.actions.append(RuleAction{QStringLiteral("aircon-02"), QStringLiteral("switch"),
                                   QJsonObject{{QStringLiteral("on"), 0}}});
    cold.cooldownSec = 180;
    rules.append(cold);

    AutomationRule lockOff;
    lockOff.id = QStringLiteral("rule-lock-%1").arg(stamp);
    lockOff.name = QStringLiteral("大门上锁后关客厅主灯");
    lockOff.conditions.append(RuleCondition{QStringLiteral("lock-01"), QStringLiteral("locked"),
                                            QStringLiteral("=="), 1.0});
    lockOff.actions.append(RuleAction{QStringLiteral("light-01"), QStringLiteral("switch"),
                                      QJsonObject{{QStringLiteral("on"), 0}}});
    lockOff.cooldownSec = 60;
    rules.append(lockOff);
    return rules;
}
