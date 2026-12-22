#pragma once

#include "protocol/Hours.h"
#include "protocol/SessionFilter.h"

#include <QJsonObject>
#include <QList>
#include <QStringList>

namespace highraven
{

// Whether both let the same sessions in, whatever the order of their values.
bool isSame(const SessionFilter &a, const SessionFilter &b);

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
// Whether both show the same.
bool isSame(const FilterSettings &a, const FilterSettings &b);

// Finish: what may end soonest, by Session::timeLeft(), and then those that it cannot tell of.
enum class SessionOrder { NeedsInput, Status, Finish, LastActivity, Start, Title };
inline constexpr SessionOrder kSessionOrders[] = {
    SessionOrder::NeedsInput,   SessionOrder::Status, SessionOrder::Finish,
    SessionOrder::LastActivity, SessionOrder::Start,  SessionOrder::Title};
QString toText(SessionOrder order);
QString nameOf(SessionOrder order);
// Whether the order can go the other way: those of a time or of the title. Needs input first and
// the status put what is mine to do first, and the other way round would only bury it.
bool canReverse(SessionOrder order);
// "Newest first" and "Oldest first", or "A to Z" and "Z to A".
QString directionName(SessionOrder order, bool reversed);

// The settings of a session list (docs/design.md, "Panel types").
struct SessionListSettings {
    SessionFilter filter;
    bool usesDashboardFilter = true;              // as in FilterSettings
    QList<GroupLevel> group{GroupLevel::Project}; // outermost first
    SessionOrder order = SessionOrder::NeedsInput;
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
    bool archived = false;
    QStringList collapsed; // the paths of groups; the newest last
    QStringList pinned;    // the paths of groups that go before the others at their level
    QJsonObject stored;

    void setCollapsed(const QString &path, bool isCollapsed);
    void setPinned(const QString &path, bool isPinned);
    bool isReversed() const { return reversed && canReverse(order); }

    static SessionListSettings fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
};
// Whether both show the same. Which groups are collapsed or pinned does not count: both are
// saved as soon as they change.
bool isSame(const SessionListSettings &a, const SessionListSettings &b);

} // namespace highraven
