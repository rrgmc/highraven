#pragma once

#include "ui/data/CollectorData.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"

#include <QObject>

#include <functional>
#include <memory>
#include <vector>

namespace highraven
{

// The groups of some sessions, each with its count.
struct CountedGroups {
    QList<GroupLevel> group; // the levels, outermost first
    // The headings of the groups, each before those in it. Without any level, one for all of the
    // sessions, which is no group (its path is empty).
    std::vector<SessionRow> rows;
    // The innermost groups wherever they are, in their order: the columns of a table.
    std::vector<SessionRow> columns;
    int sessionCount = 0;
    int needsInputCount = 0;

    bool operator==(const CountedGroups &) const = default;
};
// `groupedBy` gives the groups of the same sessions with any levels, as groupsOf() does.
CountedGroups countGroups(const QList<GroupLevel> &group,
                          const std::function<SessionRows(const QList<GroupLevel> &)> &groupedBy);

// How many sessions each group has, from the one copy that all panels share.
class SessionCounts : public QObject
{
    Q_OBJECT

public:
    explicit SessionCounts(CollectorData &data, QObject *parent = nullptr);

    // Which sessions count: the panel's filter, and what is around the panel.
    void setFilter(const PanelFilter &filter, const SessionFilter &outer);
    void setGroup(const QList<GroupLevel> &group); // outermost first
    // While nobody sees the panel, it does no work.
    void setActive(bool active);

    // As of the last changed(). The reference stays good.
    const CountedGroups &groups() const { return m_groups; }
    // The IDs of the sessions that one of the rows or the columns counts.
    QStringList sessionsOf(const SessionRow &group) const;

signals:
    void changed();

private:
    void refresh();

    CollectorData &m_data;
    PanelFilter m_filter;
    SessionFilter m_outerFilter;
    QList<GroupLevel> m_group;
    std::shared_ptr<void> m_archived;
    CountedGroups m_groups;
    bool m_isActive = false;
};

} // namespace highraven
