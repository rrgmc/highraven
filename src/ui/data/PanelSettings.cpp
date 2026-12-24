#include "ui/data/PanelSettings.h"

#include "protocol/Json.h"

#include <QCoreApplication>

#include <algorithm>
#include <optional>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// More than anyone looks at: groups come and go, and their paths would pile up.
constexpr qsizetype kMaxGroupPaths = 200; // collapsed, and pinned

QString tr(const char *text)
{
    return QCoreApplication::translate("PanelSettings", text);
}

void putFilter(QJsonObject &json, const SessionFilter &filter, bool usesDashboardFilter)
{
    const QJsonObject merged = filterToJson(filter, json.value("filter"_L1).toObject());
    if (merged.isEmpty())
        json.remove("filter"_L1);
    else
        json.insert("filter"_L1, merged);
    if (usesDashboardFilter)
        json.remove("dashboard_filter"_L1);
    else
        json.insert("dashboard_filter"_L1, false);
}

template <typename Value, std::size_t count>
std::optional<Value> fromText(const Value (&values)[count], const QString &text)
{
    for (const Value value : values) {
        if (toText(value) == text)
            return value;
    }
    return std::nullopt;
}

// The levels that a list of the settings names, each once.
QList<GroupLevel> levelsAt(const QJsonObject &json, QLatin1StringView key)
{
    QList<GroupLevel> levels;
    const QStringList names = textsAt(json, key);
    for (const QString &text : names) {
        const auto level = fromText(kGroupLevels, text);
        if (level && !levels.contains(*level))
            levels.append(*level);
    }
    return levels;
}

// Nothing when the settings do not say it.
std::optional<bool> choiceAt(const QJsonObject &json, QLatin1StringView key)
{
    const QJsonValue value = json.value(key);
    return value.isBool() ? std::optional(value.toBool()) : std::nullopt;
}

void putChoice(QJsonObject &json, QLatin1StringView key, std::optional<bool> choice)
{
    if (choice)
        json.insert(key, *choice);
    else
        json.remove(key);
}

QJsonArray toJson(const QList<GroupLevel> &levels)
{
    QJsonArray names;
    for (const GroupLevel level : levels)
        names.append(toText(level));
    return names;
}

// Written only when it is not the usual one, so that settings of older versions stay as they were.
void putUnless(QJsonObject &json, QLatin1StringView key, const QJsonValue &value,
               const QJsonValue &usual)
{
    if (value == usual)
        json.remove(key);
    else
        json.insert(key, value);
}

} // namespace

QJsonObject filterToJson(const SessionFilter &filter, const QJsonObject &stored)
{
    QJsonObject merged = stored;
    for (const auto key : {"state"_L1, "status"_L1, "project"_L1, "machine"_L1, "account"_L1,
                           "category"_L1, "agent"_L1, "max_age_seconds"_L1})
        merged.remove(key);
    const QJsonObject known = filter.toJson();
    for (auto it = known.begin(); it != known.end(); ++it)
        merged.insert(it.key(), it.value());
    return merged;
}

FilterSettings FilterSettings::fromJson(const QJsonObject &json)
{
    std::optional<HoursCount> count;
    if (const QJsonValue value = json.value("count"_L1); value.isObject())
        count = HoursCount::fromJson(value.toObject());
    return {SessionFilter::fromJson(json.value("filter"_L1).toObject()),
            json.value("dashboard_filter"_L1).toBool(true), levelsAt(json, "columns"_L1), count,
            json};
}

QJsonObject FilterSettings::toJson() const
{
    QJsonObject json = stored;
    putFilter(json, filter, usesDashboardFilter);
    if (columns.isEmpty())
        json.remove("columns"_L1);
    else
        json.insert("columns"_L1, highraven::toJson(columns));
    if (count)
        json.insert("count"_L1, count->toJson());
    return json;
}

QString toText(GroupLevel level)
{
    switch (level) {
    case GroupLevel::Category:
        return u"category"_s;
    case GroupLevel::Project:
        return u"project"_s;
    case GroupLevel::Machine:
        return u"machine"_s;
    case GroupLevel::Account:
        return u"account"_s;
    case GroupLevel::Status:
        return u"status"_s;
    case GroupLevel::State:
        return u"state"_s;
    case GroupLevel::Agent:
        break;
    }
    return u"agent"_s;
}

QString nameOf(GroupLevel level)
{
    switch (level) {
    case GroupLevel::Category:
        return tr("Category");
    case GroupLevel::Project:
        return tr("Project");
    case GroupLevel::Machine:
        return tr("Machine");
    case GroupLevel::Account:
        return tr("Account");
    case GroupLevel::Status:
        return tr("Status");
    case GroupLevel::State:
        return tr("State");
    case GroupLevel::Agent:
        break;
    }
    return tr("Agent");
}

SessionFilter::Field SessionFilter::*filterFieldOf(GroupLevel level)
{
    switch (level) {
    case GroupLevel::Category:
        return &SessionFilter::category;
    case GroupLevel::Project:
        return &SessionFilter::project;
    case GroupLevel::Machine:
        return &SessionFilter::machine;
    case GroupLevel::Account:
        return &SessionFilter::account;
    case GroupLevel::Status:
        return &SessionFilter::status;
    case GroupLevel::State:
        return &SessionFilter::state;
    case GroupLevel::Agent:
        break;
    }
    return &SessionFilter::agent;
}

QString toText(SessionOrder order)
{
    switch (order) {
    case SessionOrder::Status:
        return u"status"_s;
    case SessionOrder::Finish:
        return u"finish"_s;
    case SessionOrder::LastActivity:
        return u"last_activity"_s;
    case SessionOrder::Start:
        return u"start"_s;
    case SessionOrder::Title:
        break;
    }
    return u"title"_s;
}

QString nameOf(SessionOrder order)
{
    switch (order) {
    case SessionOrder::Status:
        return tr("Status");
    case SessionOrder::Finish:
        return tr("Finishes soonest");
    case SessionOrder::LastActivity:
        return tr("Last activity");
    case SessionOrder::Start:
        return tr("Start");
    case SessionOrder::Title:
        break;
    }
    return tr("Title");
}

bool canReverse(SessionOrder order)
{
    return order == SessionOrder::LastActivity || order == SessionOrder::Start ||
           order == SessionOrder::Title;
}

QString directionName(SessionOrder order, bool reversed)
{
    if (order == SessionOrder::Title)
        return reversed ? tr("Z to A") : tr("A to Z");
    return reversed ? tr("Oldest first") : tr("Newest first");
}

QString toText(GroupColouring colouring)
{
    switch (colouring) {
    case GroupColouring::One:
        return u"one"_s;
    case GroupColouring::Each:
        return u"each"_s;
    case GroupColouring::None:
        break;
    }
    return u"none"_s;
}

void SessionListSettings::setCollapsed(const QString &path, bool isCollapsed)
{
    collapsed.removeAll(path);
    if (isCollapsed)
        collapsed.append(path);
    if (collapsed.size() > kMaxGroupPaths)
        collapsed.remove(0, collapsed.size() - kMaxGroupPaths);
}

void SessionListSettings::setPinned(const QString &path, bool isPinned)
{
    pinned.removeAll(path);
    if (isPinned)
        pinned.append(path);
    if (pinned.size() > kMaxGroupPaths)
        pinned.remove(0, pinned.size() - kMaxGroupPaths);
}

SessionListSettings SessionListSettings::fromJson(const QJsonObject &json)
{
    SessionListSettings settings;
    settings.stored = json;
    settings.filter = SessionFilter::fromJson(json.value("filter"_L1).toObject());
    settings.usesDashboardFilter = json.value("dashboard_filter"_L1).toBool(true);
    if (json.value("group"_L1).isArray())
        settings.group = levelsAt(json, "group"_L1);
    const QString orderText = json.value("order"_L1).toString();
    const std::optional<SessionOrder> order = fromText(kSessionOrders, orderText);
    settings.order = order.value_or(settings.order);
    // Once "needs_input" was an order of its own, and the others did without it.
    settings.needsInputFirst = json.value("needs_input_first"_L1).toBool(!order);
    // That one had no other way, whatever was kept beside it.
    settings.reversed =
        orderText != "needs_input"_L1 && json.value("reversed"_L1).toBool(settings.reversed);
    settings.tasks = json.value("tasks"_L1).toBool(settings.tasks);
    settings.summaries = json.value("summaries"_L1).toBool(settings.summaries);
    settings.repositories = json.value("repositories"_L1).toBool(settings.repositories);
    // Before this switch, a list without the repositories had none of these either.
    settings.pulls = json.value("pulls"_L1).toBool(settings.repositories);
    settings.context = json.value("context"_L1).toBool(settings.context);
    settings.times = json.value("times"_L1).toBool(settings.times);
    settings.symbols = {choiceAt(json, "state_as_circle"_L1),
                        choiceAt(json, "status_as_square"_L1)};
    settings.titlesBelow = choiceAt(json, "title_below"_L1);
    settings.highlightsLatest = json.value("highlight_latest"_L1).toBool(settings.highlightsLatest);
    settings.stripes = json.value("stripes"_L1).toBool(settings.stripes);
    settings.groupColouring =
        fromText(kGroupColourings, json.value("group_colouring"_L1).toString())
            .value_or(settings.groupColouring);
    settings.groupColour = json.value("group_colour"_L1).toString();
    settings.detailsBeside = json.value("details_beside"_L1).toBool(settings.detailsBeside);
    settings.detailsShare =
        std::clamp(json.value("details_share"_L1).toInt(settings.detailsShare), 10, 90);
    // Once a switch hid the ended ones. Now the filter alone says it, and lets in the same.
    if (const QString ended = highraven::toText(SessionState::Ended);
        !json.value("ended"_L1).toBool(true) && !settings.filter.state.exclude.contains(ended))
        settings.filter.state.exclude.append(ended);
    settings.archived = json.value("archived"_L1).toBool(settings.archived);
    settings.collapsed = textsAt(json, "collapsed"_L1);
    settings.pinned = textsAt(json, "pinned"_L1);
    return settings;
}

QJsonObject SessionListSettings::toJson() const
{
    QJsonObject json = stored;
    putFilter(json, filter, usesDashboardFilter);
    json.insert("group"_L1, highraven::toJson(group));
    json.insert("needs_input_first"_L1, needsInputFirst);
    json.insert("order"_L1, toText(order));
    if (reversed) // not written otherwise, so that the settings of older versions stay as they were
        json.insert("reversed"_L1, true);
    else
        json.remove("reversed"_L1);
    json.insert("tasks"_L1, tasks);
    json.insert("summaries"_L1, summaries);
    json.insert("repositories"_L1, repositories);
    json.insert("pulls"_L1, pulls);
    json.insert("context"_L1, context);
    json.insert("times"_L1, times);
    putChoice(json, "state_as_circle"_L1, symbols.state);
    putChoice(json, "status_as_square"_L1, symbols.status);
    putChoice(json, "title_below"_L1, titlesBelow);
    const SessionListSettings usual;
    putUnless(json, "highlight_latest"_L1, highlightsLatest, usual.highlightsLatest);
    putUnless(json, "stripes"_L1, stripes, usual.stripes);
    putUnless(json, "group_colouring"_L1, toText(groupColouring), toText(usual.groupColouring));
    putUnless(json, "group_colour"_L1, groupColour, QString());
    putUnless(json, "details_beside"_L1, detailsBeside, usual.detailsBeside);
    putUnless(json, "details_share"_L1, detailsShare, usual.detailsShare);
    json.remove("ended"_L1); // see fromJson()
    json.insert("archived"_L1, archived);
    if (collapsed.isEmpty())
        json.remove("collapsed"_L1);
    else
        json.insert("collapsed"_L1, QJsonArray::fromStringList(collapsed));
    if (pinned.isEmpty())
        json.remove("pinned"_L1);
    else
        json.insert("pinned"_L1, QJsonArray::fromStringList(pinned));
    return json;
}

} // namespace highraven
