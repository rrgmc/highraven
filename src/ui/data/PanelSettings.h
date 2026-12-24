#pragma once

#include "protocol/Hours.h"
#include "protocol/SessionFilter.h"
#include "ui/data/SymbolLook.h"

#include <QJsonObject>
#include <QList>
#include <QStringList>

namespace highraven
{

// The filter in the format of a file, with the keys of `stored` that this version does not know.
QJsonObject filterToJson(const SessionFilter &filter, const QJsonObject &stored);

// How the session list can be grouped, in the order in which the levels are offered.
enum class GroupLevel { Category, Project, Machine, Account, Status, State, Agent };
inline constexpr GroupLevel kGroupLevels[] = {
    GroupLevel::Category, GroupLevel::Project, GroupLevel::Machine, GroupLevel::Account,
    GroupLevel::Status,   GroupLevel::State,   GroupLevel::Agent};
QString toText(GroupLevel level); // "category", as it is saved
QString nameOf(GroupLevel level); // translated
// The field of a filter for the same thing.
SessionFilter::Field SessionFilter::*filterFieldOf(GroupLevel level);

// What every panel over sessions keeps: {"filter": {...}}. In each of these, what a newer version
// put into the settings is written back as it was.
struct FilterSettings {
    SessionFilter filter;
    // Whether the filter of its dashboard narrows it too. Written only when it does not:
    // {"dashboard_filter": false}.
    bool usesDashboardFilter = true;
    // What the lines of the activity and the hours say beside the project: {"columns":
    // ["machine"]}.
    QList<GroupLevel> columns;
    // Of an Hours panel: what it counts as time, and which sessions an hour lists, as GET /hours
    // takes it: {"count": {...}}. One saved before M19 has none, and takes the default.
    std::optional<HoursCount> count;
    QJsonObject stored; // as it was read

    static FilterSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
};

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

// The colour of the rows of groups: none, the same for all, or another for each. One that was
// chosen for a group (GroupColours) goes before all of them.
enum class GroupColouring { None, One, Each };
inline constexpr GroupColouring kGroupColourings[] = {GroupColouring::None, GroupColouring::One,
                                                      GroupColouring::Each};
QString toText(GroupColouring colouring);

// The settings of a session list (docs/design.md, "Panel types").
struct SessionListSettings {
    SessionFilter filter;
    bool usesDashboardFilter = true;              // as in FilterSettings
    QList<GroupLevel> group{GroupLevel::Project}; // outermost first
    // Those that need input go before the others and the ended ones after them, whatever the order
    // and its direction, which then hold within each part.
    bool needsInputFirst = true;
    SessionOrder order = SessionOrder::LastActivity;
    // The other way than the order's own: the oldest first, or Z to A. Kept when the order cannot
    // go the other way, and only counts with one that can.
    bool reversed = false;
    bool tasks = true; // the step that a session works on
    bool summaries = true;
    bool repositories = true; // the repositories and branches under a session
    // Its pull requests and checks: under it with their repositories, or beside its title without.
    bool pulls = true;
    bool context = true; // how full its context is
    bool times = true;   // how long it worked, and how long ago it was active
    // Written only when it was chosen for this list: {"state_as_circle": true,
    // "status_as_square": false}.
    SymbolChoice symbols;
    // Whether the titles have a line of their own. Written only when chosen too: {"title_below":
    // true}.
    std::optional<bool> titlesBelow;
    // Written only when they are not as here: {"highlight_latest": false, "stripes": true,
    // "group_colouring": "one", "group_colour": "#3b82f6", "details_beside": true}.
    bool highlightsLatest = true; // the session of each group that was active last
    bool stripes = false;         // every other row a little darker
    GroupColouring groupColouring = GroupColouring::None;
    QString groupColour;        // with One
    bool detailsBeside = false; // a click on a session shows its details at the right of the list
    int detailsShare = 50;      // how much of the width they have there, in percent
    bool archived = false;
    QStringList collapsed; // the paths of groups; the newest last
    QStringList pinned;    // the paths of groups that go before the others at their level
    QJsonObject stored;

    void setCollapsed(const QString &path, bool isCollapsed);
    void setPinned(const QString &path, bool isPinned);
    bool isReversed() const { return reversed && canReverse(order); }
    // In a list by last activity its place says it already.
    bool showsLatest() const { return highlightsLatest && order != SessionOrder::LastActivity; }

    static SessionListSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
};

} // namespace highraven
