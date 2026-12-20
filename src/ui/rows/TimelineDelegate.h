#pragma once

#include "ui/data/ActivityModel.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of one session's timeline: dots on a line that joins those of a day, what happened at
// each, and how long a state lasted.
class TimelineDelegate : public RowDelegate
{
    Q_OBJECT

public:
    explicit TimelineDelegate(const ActivityModel &model, QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    const ActivityRow *rowAt(int row) const; // null outside of the list
    Time endOf(int row) const; // of the state that began there; not set while it lasts

    const ActivityModel &m_model;
};

} // namespace highraven
