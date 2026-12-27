#pragma once

#include "ui/data/ActivityModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionContext.h"
#include "ui/rows/RowDelegate.h"

#include <QHash>
#include <QIcon>

#include <utility>

namespace highraven
{

// A line of the activity feed, or of the notices in it: when, which session, and what became of it.
// Those of one session's timeline are drawn by TimelineDelegate.
class ActivityDelegate : public RowDelegate
{
    Q_OBJECT

public:
    ActivityDelegate(const ActivityModel &model, const SessionContext &context,
                     QObject *parent = nullptr);

    // Those that show beside the project.
    void setColumns(const QList<GroupLevel> &columns) { m_columns = columns; }

    // The color that marks an entry: the state after it, but for what is not about the state.
    static QColor markOf(const Activity &entry);
    // The line of its own under an entry. Only a summary or a notice has one, and never both.
    static QString longTextOf(const Activity &entry);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    bool showsNotices() const { return m_model.shows() == ActivityModel::Shows::Notices; }
    // The one that the notification had, with the project's icon as it is now.
    QIcon pictureOf(const Activity &notice) const;

    const ActivityModel &m_model;
    const SessionContext &m_context;
    QList<GroupLevel> m_columns;
    // By the kind of the notice and the project, until the looks change.
    mutable QHash<std::pair<QString, QString>, QIcon> m_pictures;
};

} // namespace highraven
