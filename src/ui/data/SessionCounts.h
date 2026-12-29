#pragma once

#include "ui/data/CollectorData.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"

#include <QObject>

#include <memory>
#include <vector>

namespace highraven
{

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

    const QList<GroupLevel> &group() const { return m_group; }
    // The headings of the groups, each before those in it. Without any level, one for all of the
    // sessions, which is no group (its path is empty).
    const std::vector<SessionRow> &rows() const { return m_rows; }
    // The innermost groups wherever they are, in their order: the columns of a table.
    const std::vector<SessionRow> &columns() const { return m_columns; }
    int sessionCount() const { return m_sessionCount; }
    int needsInputCount() const { return m_needsInputCount; }

signals:
    void changed();

private:
    void refresh();

    CollectorData &m_data;
    PanelFilter m_filter;
    SessionFilter m_outerFilter;
    QList<GroupLevel> m_group;
    std::shared_ptr<void> m_archived;
    std::vector<SessionRow> m_rows;
    std::vector<SessionRow> m_columns;
    int m_sessionCount = 0;
    int m_needsInputCount = 0;
    bool m_isActive = false;
};

} // namespace highraven
