#pragma once

#include "protocol/Hours.h"
#include "protocol/SessionFilter.h"

#include <QJsonObject>
#include <QList>
#include <QStringList>

namespace highraven
{

// The filter in the format of a file, with the keys of `stored` that this version does not know.
QJsonObject filterToJson(const SessionFilter &filter, const QJsonObject &stored);

// How the session list can be grouped, in the order in which the levels are offered.
enum class GroupLevel { Category, Project, Machine, Account, Status, Attention, Agent };
inline constexpr GroupLevel kGroupLevels[] = {
    GroupLevel::Category, GroupLevel::Project,   GroupLevel::Machine, GroupLevel::Account,
    GroupLevel::Status,   GroupLevel::Attention, GroupLevel::Agent};
QString toText(GroupLevel level); // "category", as it is saved
QString nameOf(GroupLevel level); // translated
// The field of a filter for the same thing.
SessionFilter::Field SessionFilter::*filterFieldOf(GroupLevel level);

// The filter of a panel, with all that says which sessions it lets in.
struct PanelFilter {
    SessionFilter filter;
    bool usesDashboardFilter = true;
    bool archived = false;     // whether the hidden sessions show, in a panel that can have them
    bool onlyArchived = false; // then only they do

    bool operator==(const PanelFilter &) const = default;
};

// The key of the panel whose filter this one uses in place of its own: its ID, on the same
// dashboard. Written only when there is one. A copy of the dashboard gives both panels new IDs.
inline constexpr QLatin1StringView kFilterFromKey{"filter_from"};

// What every panel over sessions keeps: {"filter": {...}}. In each of these, what a newer version
// put into the settings is written back as it was.
struct FilterSettings {
    SessionFilter filter;
    // Whether the filter of its dashboard narrows it too. Written only when it does not:
    // {"dashboard_filter": false}.
    bool usesDashboardFilter = true;
    QString filterFrom; // kFilterFromKey
    // What the lines of the activity and the hours say beside the project: {"columns":
    // ["machine"]}.
    QList<GroupLevel> columns;
    // Of an Hours panel: what it counts as time, and which sessions an hour lists, as GET /hours
    // takes it: {"count": {...}}. One without it takes the default.
    std::optional<HoursCount> count;
    QJsonObject stored; // as it was read

    static FilterSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
};

// The group of the archived sessions among those by status, whose name is "Hidden". The collector
// has no such status: an archived session keeps the one it has.
inline const QString kHiddenStatus = QStringLiteral("hidden");

// Finish: what may end soonest, by Session::timeLeft(), and then those that it cannot tell of.
enum class SessionOrder { Status, Finish, LastActivity, Start, Title };
inline constexpr SessionOrder kSessionOrders[] = {SessionOrder::Status, SessionOrder::Finish,
                                                  SessionOrder::LastActivity, SessionOrder::Start,
                                                  SessionOrder::Title};
QString toText(SessionOrder order);
QString nameOf(SessionOrder order);
// Whether the order can go the other way: those of a time or of the title. The status puts what is
// mine to do first, and the other way round would only bury it.
bool canReverse(SessionOrder order);
// "Newest first" and "Oldest first", or "A to Z" and "Z to A".
QString directionName(SessionOrder order, bool reversed);

// What may decide between the sessions that an order of one way finds alike: the orders that can go
// both ways, which leave hardly two alike themselves.
inline constexpr SessionOrder kSecondOrders[] = {SessionOrder::LastActivity, SessionOrder::Start,
                                                 SessionOrder::Title};

// Where the order by status puts the finished sessions, whose status isFinished(): where that
// status is, or before or after all others.
enum class FinishedPlace { ByStatus, First, Last };
inline constexpr FinishedPlace kFinishedPlaces[] = {FinishedPlace::ByStatus, FinishedPlace::First,
                                                    FinishedPlace::Last};
QString toText(FinishedPlace place);
QString nameOf(FinishedPlace place);

// How the groups of the first level show: one under the other, as columns side by side, or each in
// a tab. The other levels are headings in all of them.
enum class GroupView { List, Columns, Tabs };
inline constexpr GroupView kGroupViews[] = {GroupView::List, GroupView::Columns, GroupView::Tabs};
QString toText(GroupView view);
QString nameOf(GroupView view);

// The color of the rows of groups: none, the same for all, or another for each. One that was
// chosen for a group (GroupColors) goes before all of them.
enum class GroupColoring { None, One, Each };
inline constexpr GroupColoring kGroupColorings[] = {GroupColoring::None, GroupColoring::One,
                                                    GroupColoring::Each};
QString toText(GroupColoring coloring);

// The type of the panels that are session lists, and the key of their layout.
inline constexpr QLatin1StringView kSessionListType{"sessions"};
inline constexpr QLatin1StringView kLayoutKey{"layout"};
// The type of the panels with the details of a session, and the key of the session list that they
// go by: the ID of its panel, on the same dashboard. Without it they go by all lists there. A copy
// of the dashboard gives both panels new IDs.
inline constexpr QLatin1StringView kSessionDetailsType{"details"};
inline constexpr QLatin1StringView kListKey{"list"};
// The ID of the session that such a panel keeps, whatever is selected. Written only while there is
// one. An exported dashboard leaves it out, as another collector does not know the session.
inline constexpr QLatin1StringView kPinnedKey{"pinned"};
// Whether they have the timeline, and whether it goes beside the rest where there is room. Written
// only when they do not: {"timeline": false, "timeline_beside": false}.
inline constexpr QLatin1StringView kTimelineKey{"timeline"};
inline constexpr QLatin1StringView kTimelineBesideKey{"timeline_beside"};

// The settings of a session list (docs/design.md, "Panel types").
struct SessionListSettings {
    SessionFilter filter;
    bool usesDashboardFilter = true;              // as in FilterSettings
    QString filterFrom;                           // this too
    QList<GroupLevel> group{GroupLevel::Project}; // outermost first
    // Written only when they are not as here: {"group_view": "tabs", "group_tab":
    // "project=example%2Fshop"}. The phone apps do without them.
    GroupView groupView = GroupView::List;
    QString groupTab; // the path of the group whose tab the user chose last
    // Those that need input go before the others and the ended ones after them, whatever the order
    // and its direction, which then hold within each part.
    bool needsInputFirst = true;
    // The favorites go before the others too, after those that need input where these are first.
    // One that is out of my way stays after the others. Written only when they do:
    // {"favorites_first": true}.
    bool favoritesFirst = false;
    // Those that their level puts off (Session::isPutOff()) go after all others, also after the
    // ended ones. Without it only those that are out of my way do, and before the ended ones where
    // what needs input is first. Written only when they do: {"held_last": true}.
    bool heldLast = false;
    SessionOrder order = SessionOrder::LastActivity;
    // The other way than the order's own: the oldest first, or Z to A. Kept when the order cannot
    // go the other way, and only counts with one that can.
    bool reversed = false;
    // Between those that are alike in an order that goes one way only: one of kSecondOrders, and
    // whether it goes the other way. Written only when they are not as here: {"then_by": "start",
    // "then_reversed": true}. Kept, as `finished`, with an order that they do not count with.
    SessionOrder thenBy = SessionOrder::LastActivity;
    bool thenReversed = false;
    // Only counts with the order by status: {"finished": "last"}.
    FinishedPlace finished = FinishedPlace::ByStatus;
    // How its sessions look: the ID of a layout (SessionLayouts), or empty for the default one.
    QString layout;
    // Written only when they are not as here: {"group_icons": true, "group_colouring": "one",
    // "group_colour": "#3b82f6"}.
    // Whether the header of a project, a machine, an account or an agent has the icon of its pill.
    bool groupIcons = false;
    GroupColoring groupColoring = GroupColoring::None;
    QString groupColor;    // with One
    bool archived = false; // whether they show
    // Then only they do, beside those with the statuses that the filter asks for: {"archived":
    // true, "archived_only": true}.
    bool onlyArchived = false;
    QStringList collapsed; // the paths of groups; the newest last
    QStringList pinned;    // the paths of groups that go before the others at their level
    QJsonObject stored;

    void setCollapsed(const QString &path, bool isCollapsed);
    void setPinned(const QString &path, bool isPinned);
    // How they show now: without groups there is only the list.
    GroupView shownView() const { return group.isEmpty() ? GroupView::List : groupView; }
    // Whether the groups of this level are the columns, or the tabs.
    bool isColumn(GroupLevel level) const { return isFirstOf(GroupView::Columns, level); }
    bool isTab(GroupLevel level) const { return isFirstOf(GroupView::Tabs, level); }
    bool isReversed() const { return reversed && canReverse(order); }
    // Whether the one that was active last can stand out: in a list by last activity its place says
    // it already.
    bool marksLatest() const { return order != SessionOrder::LastActivity; }

    // Those of a new list: what I am done with goes last or is left out, and the favorites go
    // first. A saved list without these keys has them off, so they are no defaults of the fields.
    static SessionListSettings ofNewList();
    static SessionListSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;

private:
    bool isFirstOf(GroupView view, GroupLevel level) const
    {
        return shownView() == view && group.first() == level;
    }
};

// How a panel with the counts shows its groups. The innermost ones are the boxes, or the columns of
// a table, and those around them are their headings.
enum class CountsView {
    Boxes, // large ones under a heading
    Lines, // small ones beside the name
    Cards, // large ones, in a card for each heading
    Table  // a number for each heading and column
};
inline constexpr CountsView kCountsViews[] = {CountsView::Boxes, CountsView::Lines,
                                              CountsView::Cards, CountsView::Table};
QString toText(CountsView view);
QString nameOf(CountsView view);

// The settings of a panel with the counts of the groups.
struct SessionCountsSettings {
    SessionFilter filter;
    bool usesDashboardFilter = true;                                  // as in FilterSettings
    QString filterFrom;                                               // this too
    QList<GroupLevel> group{GroupLevel::Project, GroupLevel::Status}; // outermost first
    // Written only when they are not as here: {"view": "table", "centered": true,
    // "group_icons": true, "archived": true, "archived_only": true}. The last two are as
    // in SessionListSettings.
    CountsView view = CountsView::Boxes;
    bool centered = false; // the text in the boxes; the numbers of a table always are
    bool groupIcons = false;
    bool archived = false;
    bool onlyArchived = false;
    QJsonObject stored;

    static SessionCountsSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
};

// Fullest: the account with the fullest limit first, and those of which nothing is known last.
enum class UsageOrder { Fullest, Name };

// The settings of a panel with the usage of the accounts.
struct UsageSettings {
    SessionFilter filter;            // of the account and the agent alone
    bool usesDashboardFilter = true; // as in FilterSettings
    QString filterFrom;              // this too
    // Written only when they are not as here: {"order": "name", "model_limits": false}.
    UsageOrder order = UsageOrder::Fullest;
    bool modelLimits = true; // also the limits that are for one model or some
    QJsonObject stored;

    // What counts here of a filter over sessions.
    static SessionFilter ofAccounts(const SessionFilter &filter);
    static UsageSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
};

// How a panel with the computers shows how busy each one is: over the last hour, the same in rows
// as low as those with bars, or only now.
enum class ComputersView { History, SmallHistory, Bars };
inline constexpr ComputersView kComputersViews[] = {
    ComputersView::History, ComputersView::SmallHistory, ComputersView::Bars};
QString toText(ComputersView view);
QString nameOf(ComputersView view);

// The settings of a panel with the computers.
struct ComputersSettings {
    SessionFilter filter;            // of the machine alone
    bool usesDashboardFilter = true; // as in FilterSettings
    QString filterFrom;              // this too
    // Written only for the others: {"view": "small_history"} or {"view": "bars"}.
    ComputersView view = ComputersView::History;
    QJsonObject stored;

    // What counts here of a filter over sessions.
    static SessionFilter ofComputers(const SessionFilter &filter);
    static ComputersSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
};

} // namespace highraven
