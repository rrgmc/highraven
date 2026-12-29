#include "ui/data/SessionCounts.h"

#include <algorithm>
#include <utility>

namespace highraven
{

CountedGroups countGroups(const QList<GroupLevel> &group,
                          const std::function<SessionRows(const QList<GroupLevel> &)> &groupedBy)
{
    SessionRows built = groupedBy(group);
    if (group.isEmpty() && built.sessionCount > 0) {
        SessionRow all;
        all.isGroup = true;
        all.label = SessionCounts::tr("All sessions");
        all.count = built.sessionCount;
        all.needsInput = built.needsInputCount;
        built.rows.push_back(std::move(all));
    }
    return {.group = group,
            .rows = std::move(built.rows),
            .columns =
                group.size() > 1 ? groupedBy({group.last()}).rows : std::vector<SessionRow>(),
            .sessionCount = built.sessionCount,
            .needsInputCount = built.needsInputCount};
}

SessionCounts::SessionCounts(CollectorData &data, QObject *parent) : QObject(parent), m_data(data)
{
    connect(&data, &CollectorData::reloaded, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::sessionsChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::categoriesChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::attentionChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::looksChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::searchChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::clockTicked, this, [this] {
        if (m_filter.filter.goesByTime() || m_outerFilter.goesByTime())
            refresh();
    });
}

void SessionCounts::setFilter(const PanelFilter &filter, const SessionFilter &outer)
{
    if (filter == m_filter && outer == m_outerFilter)
        return;
    m_filter = filter;
    m_outerFilter = outer;
    if (!filter.archived)
        m_archived.reset();
    else if (!m_archived)
        m_archived = m_data.needArchived();
    refresh();
}

void SessionCounts::setGroup(const QList<GroupLevel> &group)
{
    if (group == m_group)
        return;
    m_group = group;
    refresh();
}

void SessionCounts::setActive(bool active)
{
    if (std::exchange(m_isActive, active) != active)
        refresh();
}

QStringList SessionCounts::sessionsOf(const SessionRow &group) const
{
    SessionListSettings settings;
    settings.filter = m_filter.filter;
    settings.archived = m_filter.archived;
    settings.onlyArchived = m_filter.onlyArchived;
    if (group.path.isEmpty()) // all of the sessions
        settings.group.clear();
    else if (group.depth == 0) // a column of a table is of the innermost level alone
        settings.group = {group.level};
    else
        settings.group = m_groups.group;
    const std::vector<SessionRow> rows =
        rowsOf(m_data.sessions(), m_data.categories(), settings, m_data.search(), m_data.asOf(),
               m_outerFilter, m_data.attention())
            .rows;
    auto row = rows.begin();
    if (!group.path.isEmpty()) {
        row = std::ranges::find(rows, group.path, &SessionRow::path);
        if (row == rows.end()) // it went meanwhile
            return {};
        ++row;
    }
    QStringList sessions;
    for (; row != rows.end() && (group.path.isEmpty() || row->depth > group.depth); ++row) {
        if (row->session)
            sessions << row->session->session.id;
    }
    return sessions;
}

void SessionCounts::refresh()
{
    if (!m_isActive)
        return;
    const auto groupedBy = [this](const QList<GroupLevel> &group) {
        return groupsOf(m_data.sessions(), m_data.categories(), m_filter, group, m_data.search(),
                        m_data.asOf(), m_outerFilter, m_data.attention(), m_data.looks());
    };
    CountedGroups groups = countGroups(m_group, groupedBy);
    for (const SessionRow &row : groups.rows) {
        // The others have a color of their own already.
        if (!row.value.isEmpty() && isPillLevel(row.level))
            m_data.giveGroupColor(row.level, row.value);
    }
    if (groups == m_groups)
        return;
    m_groups = std::move(groups);
    emit changed();
}

} // namespace highraven
