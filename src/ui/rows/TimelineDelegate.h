#pragma once

#include "ui/data/TimelineModel.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of a session's timeline: a day with the strip of how it was spent, a turn with what
// happened in it, or one of its entries. The colors are explained above the newest day.
class TimelineDelegate : public RowDelegate
{
    Q_OBJECT

public:
    TimelineDelegate(const TimelineModel &model, QObject *parent);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

    static QColor colorOf(Spent spent);

private:
    void arrangeLook(RowDrawing &drawing, int right, const RowStyle &style) const;
    void arrangeDay(RowDrawing &drawing, const TimelineRow &row, int right,
                    const RowStyle &style) const;
    void arrangeTurn(RowDrawing &drawing, const TimelineRow &row, int right,
                     const RowStyle &style) const;
    void arrangeEntry(RowDrawing &drawing, const TimelineRow &row, int right,
                      const RowStyle &style) const;

    const TimelineModel &m_model;
};

} // namespace highraven
