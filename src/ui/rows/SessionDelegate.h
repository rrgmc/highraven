#pragma once

#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of the session list (docs/design.md, "A session's line"). A wide one has its numbers in
// columns at the right; a narrow one has them on a second line.
class SessionDelegate : public RowDelegate
{
    Q_OBJECT

public:
    SessionDelegate(const SessionListModel &model, const CollectorData &data,
                    QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    void arrangeGroup(RowDrawing &drawing, const SessionRow &row, int width,
                      const RowStyle &style) const;
    void arrangeSession(RowDrawing &drawing, const SessionRow &row, int width, bool isNarrow,
                        const RowStyle &style) const;

    const SessionListModel &m_model;
    const CollectorData &m_data;
};

} // namespace highraven
