#include "ui/data/SessionCounts.h"

#include <utility>

namespace highraven
{

SessionCounts::SessionCounts(CollectorData &data, QObject *parent) : QObject(parent), m_data(data)
{
    connect(&data, &CollectorData::reloaded, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::sessionsChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::categoriesChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::attentionChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::searchChanged, this, &SessionCounts::refresh);
    connect(&data, &CollectorData::clockTicked, this, [this] {
        if (m_filter.filter.maxAge.count() > 0 || m_outerFilter.maxAge.count() > 0)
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

void SessionCounts::refresh()
{
    if (!m_isActive)
        return;
    const auto groupedBy = [this](const QList<GroupLevel> &group) {
        return groupsOf(m_data.sessions(), m_data.categories(), m_filter, group, m_data.search(),
                        m_data.asOf(), m_outerFilter, m_data.attention());
    };
    SessionRows built = groupedBy(m_group);
    for (const SessionRow &row : built.rows) {
        // The others have a color of their own already.
        if (!row.value.isEmpty() && isPillLevel(row.level))
            m_data.giveGroupColor(row.level, row.value);
    }
    if (m_group.isEmpty() && built.sessionCount > 0) {
        SessionRow all;
        all.isGroup = true;
        all.label = tr("All sessions");
        all.count = built.sessionCount;
        all.needsInput = built.needsInputCount;
        built.rows.push_back(std::move(all));
    }
    std::vector<SessionRow> columns =
        m_group.size() > 1 ? groupedBy({m_group.last()}).rows : std::vector<SessionRow>();
    if (built.rows == m_rows && columns == m_columns && built.sessionCount == m_sessionCount &&
        built.needsInputCount == m_needsInputCount)
        return;
    m_rows = std::move(built.rows);
    m_columns = std::move(columns);
    m_sessionCount = built.sessionCount;
    m_needsInputCount = built.needsInputCount;
    emit changed();
}

} // namespace highraven
