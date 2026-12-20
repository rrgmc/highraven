#pragma once

#include "ui/data/ActivityModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of the activity feed, or of the notices in it: when, which session, and what became of it.
// Those of one session's timeline are drawn by TimelineDelegate.
class ActivityDelegate : public RowDelegate
{
    Q_OBJECT

public:
    explicit ActivityDelegate(const ActivityModel &model, QObject *parent = nullptr);

    // Those that show beside the project.
    void setColumns(const QList<GroupLevel> &columns) { m_columns = columns; }

    // The colour that marks an entry: the state after it, but for what is not about the state.
    static QColor markOf(const Activity &entry);
    // The line of its own under an entry. Only a summary or a notice has one, and never both.
    static const QString &longTextOf(const Activity &entry);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    bool showsNotices() const { return m_model.shows() == ActivityModel::Shows::Notices; }

    const ActivityModel &m_model;
    QList<GroupLevel> m_columns;
};

} // namespace highraven
