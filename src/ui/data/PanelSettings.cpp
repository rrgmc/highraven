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

QJsonArray toJson(const QList<GroupLevel> &levels)
{
    QJsonArray names;
    for (const GroupLevel level : levels)
        names.append(toText(level));
    return names;
}

// Written only when it is not the usual one.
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
    for (const auto key :
         {"status"_L1, "project"_L1, "machine"_L1, "account"_L1, "category"_L1, "agent"_L1,
          "attention"_L1, "switches"_L1, "active"_L1, "max_age_seconds"_L1})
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
            json.value("dashboard_filter"_L1).toBool(true),
            json.value(kFilterFromKey).toString(),
            levelsAt(json, "columns"_L1),
            count,
            json};
}

QJsonObject FilterSettings::toJson() const
{
    QJsonObject json = stored;
    putFilter(json, filter, usesDashboardFilter);
    putUnless(json, kFilterFromKey, filterFrom, QString());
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
    case GroupLevel::Attention:
        return u"attention"_s;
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
    case GroupLevel::Attention:
        return tr("Attention");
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
    case GroupLevel::Attention:
        return &SessionFilter::attention;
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

QString toText(FinishedPlace place)
{
    switch (place) {
    case FinishedPlace::First:
        return u"first"_s;
    case FinishedPlace::Last:
        return u"last"_s;
    case FinishedPlace::ByStatus:
        break;
    }
    return u"by_status"_s;
}

QString nameOf(FinishedPlace place)
{
    switch (place) {
    case FinishedPlace::First:
        return tr("Finished first");
    case FinishedPlace::Last:
        return tr("Finished last");
    case FinishedPlace::ByStatus:
        break;
    }
    return tr("Finished by status");
}

QString toText(GroupView view)
{
    switch (view) {
    case GroupView::Columns:
        return u"columns"_s;
    case GroupView::Tabs:
        return u"tabs"_s;
    case GroupView::List:
        break;
    }
    return u"list"_s;
}

QString nameOf(GroupView view)
{
    switch (view) {
    case GroupView::Columns:
        return tr("Side by side");
    case GroupView::Tabs:
        return tr("Each in a tab");
    case GroupView::List:
        break;
    }
    return tr("One under the other");
}

QString toText(GroupColoring coloring)
{
    switch (coloring) {
    case GroupColoring::One:
        return u"one"_s;
    case GroupColoring::Each:
        return u"each"_s;
    case GroupColoring::None:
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

SessionListSettings SessionListSettings::ofNewList()
{
    SessionListSettings settings;
    settings.favoritesFirst = true;
    settings.heldLast = true;
    settings.filter.status.exclude = {toText(SessionStatus::Kind::Ended)};
    return settings;
}

SessionListSettings SessionListSettings::fromJson(const QJsonObject &json)
{
    SessionListSettings settings;
    settings.stored = json;
    settings.filter = SessionFilter::fromJson(json.value("filter"_L1).toObject());
    settings.usesDashboardFilter = json.value("dashboard_filter"_L1).toBool(true);
    settings.filterFrom = json.value(kFilterFromKey).toString();
    if (json.value("group"_L1).isArray())
        settings.group = levelsAt(json, "group"_L1);
    settings.groupView =
        fromText(kGroupViews, json.value("group_view"_L1).toString()).value_or(settings.groupView);
    settings.groupTab = json.value("group_tab"_L1).toString();
    const QString orderText = json.value("order"_L1).toString();
    const std::optional<SessionOrder> order = fromText(kSessionOrders, orderText);
    settings.order = order.value_or(settings.order);
    // Once "needs_input" was an order of its own, and the others did without it.
    settings.needsInputFirst = json.value("needs_input_first"_L1).toBool(!order);
    settings.favoritesFirst = json.value("favorites_first"_L1).toBool(settings.favoritesFirst);
    settings.heldLast = json.value("held_last"_L1).toBool(settings.heldLast);
    // That one had no other way, whatever was kept beside it.
    settings.reversed =
        orderText != "needs_input"_L1 && json.value("reversed"_L1).toBool(settings.reversed);
    settings.thenBy =
        fromText(kSecondOrders, json.value("then_by"_L1).toString()).value_or(settings.thenBy);
    settings.thenReversed = json.value("then_reversed"_L1).toBool(settings.thenReversed);
    settings.finished =
        fromText(kFinishedPlaces, json.value("finished"_L1).toString()).value_or(settings.finished);
    settings.layout = json.value(kLayoutKey).toString();
    settings.groupIcons = json.value("group_icons"_L1).toBool(settings.groupIcons);
    settings.groupColoring = fromText(kGroupColorings, json.value("group_colouring"_L1).toString())
                                 .value_or(settings.groupColoring);
    settings.groupColor = json.value("group_colour"_L1).toString();
    settings.archived = json.value("archived"_L1).toBool(settings.archived);
    settings.onlyArchived = settings.archived && json.value("archived_only"_L1).toBool();
    settings.collapsed = textsAt(json, "collapsed"_L1);
    settings.pinned = textsAt(json, "pinned"_L1);
    return settings;
}

QJsonObject SessionListSettings::toJson() const
{
    QJsonObject json = stored;
    putFilter(json, filter, usesDashboardFilter);
    putUnless(json, kFilterFromKey, filterFrom, QString());
    json.insert("group"_L1, highraven::toJson(group));
    json.insert("needs_input_first"_L1, needsInputFirst);
    json.insert("order"_L1, toText(order));
    putUnless(json, "reversed"_L1, reversed, false);
    putUnless(json, kLayoutKey, layout, QString());
    const SessionListSettings usual;
    putUnless(json, "favorites_first"_L1, favoritesFirst, usual.favoritesFirst);
    putUnless(json, "held_last"_L1, heldLast, usual.heldLast);
    putUnless(json, "then_by"_L1, toText(thenBy), toText(usual.thenBy));
    putUnless(json, "then_reversed"_L1, thenReversed, usual.thenReversed);
    putUnless(json, "finished"_L1, toText(finished), toText(usual.finished));
    putUnless(json, "group_view"_L1, toText(groupView), toText(usual.groupView));
    putUnless(json, "group_tab"_L1, groupTab, QString());
    putUnless(json, "group_icons"_L1, groupIcons, usual.groupIcons);
    putUnless(json, "group_colouring"_L1, toText(groupColoring), toText(usual.groupColoring));
    putUnless(json, "group_colour"_L1, groupColor, QString());
    json.insert("archived"_L1, archived);
    putUnless(json, "archived_only"_L1, archived && onlyArchived, false);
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

QString toText(CountsView view)
{
    switch (view) {
    case CountsView::Lines:
        return u"lines"_s;
    case CountsView::Cards:
        return u"cards"_s;
    case CountsView::Table:
        return u"table"_s;
    case CountsView::Boxes:
        break;
    }
    return u"boxes"_s;
}

QString nameOf(CountsView view)
{
    switch (view) {
    case CountsView::Lines:
        return tr("Compact lines");
    case CountsView::Cards:
        return tr("Cards");
    case CountsView::Table:
        return tr("Table");
    case CountsView::Boxes:
        break;
    }
    return tr("Large boxes");
}

SessionCountsSettings SessionCountsSettings::fromJson(const QJsonObject &json)
{
    SessionCountsSettings settings;
    settings.stored = json;
    settings.filter = SessionFilter::fromJson(json.value("filter"_L1).toObject());
    settings.usesDashboardFilter = json.value("dashboard_filter"_L1).toBool(true);
    settings.filterFrom = json.value(kFilterFromKey).toString();
    if (json.value("group"_L1).isArray())
        settings.group = levelsAt(json, "group"_L1);
    settings.view =
        fromText(kCountsViews, json.value("view"_L1).toString()).value_or(settings.view);
    settings.centered = json.value("centered"_L1).toBool();
    settings.groupIcons = json.value("group_icons"_L1).toBool();
    settings.archived = json.value("archived"_L1).toBool();
    settings.onlyArchived = settings.archived && json.value("archived_only"_L1).toBool();
    return settings;
}

QJsonObject SessionCountsSettings::toJson() const
{
    QJsonObject json = stored;
    putFilter(json, filter, usesDashboardFilter);
    putUnless(json, kFilterFromKey, filterFrom, QString());
    json.insert("group"_L1, highraven::toJson(group));
    putUnless(json, "view"_L1, toText(view), toText(CountsView::Boxes));
    putUnless(json, "centered"_L1, centered, false);
    putUnless(json, "group_icons"_L1, groupIcons, false);
    putUnless(json, "archived"_L1, archived, false);
    putUnless(json, "archived_only"_L1, archived && onlyArchived, false);
    return json;
}

SessionFilter UsageSettings::ofAccounts(const SessionFilter &filter)
{
    SessionFilter own;
    own.account = filter.account;
    own.agent = filter.agent;
    return own;
}

UsageSettings UsageSettings::fromJson(const QJsonObject &json)
{
    UsageSettings settings;
    settings.stored = json;
    settings.filter = ofAccounts(SessionFilter::fromJson(json.value("filter"_L1).toObject()));
    settings.usesDashboardFilter = json.value("dashboard_filter"_L1).toBool(true);
    settings.filterFrom = json.value(kFilterFromKey).toString();
    if (json.value("order"_L1) == "name"_L1)
        settings.order = UsageOrder::Name;
    settings.modelLimits = json.value("model_limits"_L1).toBool(true);
    return settings;
}

QJsonObject UsageSettings::toJson() const
{
    QJsonObject json = stored;
    putFilter(json, filter, usesDashboardFilter);
    putUnless(json, kFilterFromKey, filterFrom, QString());
    putUnless(json, "order"_L1, order == UsageOrder::Name ? "name"_L1 : "fullest"_L1, "fullest"_L1);
    putUnless(json, "model_limits"_L1, modelLimits, true);
    return json;
}

QString toText(ComputersView view)
{
    switch (view) {
    case ComputersView::SmallHistory:
        return u"small_history"_s;
    case ComputersView::Bars:
        return u"bars"_s;
    case ComputersView::History:
        break;
    }
    return u"history"_s;
}

QString nameOf(ComputersView view)
{
    switch (view) {
    case ComputersView::SmallHistory:
        return tr("Small history");
    case ComputersView::Bars:
        return tr("Bars");
    case ComputersView::History:
        break;
    }
    return tr("History");
}

SessionFilter ComputersSettings::ofComputers(const SessionFilter &filter)
{
    SessionFilter own;
    own.machine = filter.machine;
    return own;
}

ComputersSettings ComputersSettings::fromJson(const QJsonObject &json)
{
    ComputersSettings settings;
    settings.stored = json;
    settings.filter = ofComputers(SessionFilter::fromJson(json.value("filter"_L1).toObject()));
    settings.usesDashboardFilter = json.value("dashboard_filter"_L1).toBool(true);
    settings.filterFrom = json.value(kFilterFromKey).toString();
    settings.view =
        fromText(kComputersViews, json.value("view"_L1).toString()).value_or(settings.view);
    return settings;
}

QJsonObject ComputersSettings::toJson() const
{
    QJsonObject json = stored;
    putFilter(json, filter, usesDashboardFilter);
    putUnless(json, kFilterFromKey, filterFrom, QString());
    putUnless(json, "view"_L1, toText(view), toText(ComputersView::History));
    return json;
}

} // namespace highraven
