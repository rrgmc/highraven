#pragma once

#include "ui/data/ComputersModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A computer: its name, how much of the processor and of the memory is used, and the age of that.
// Each of the two has a chart of the last hour, or only a bar. In a narrow view they go under the
// name, and in a very narrow one there are no charts.
class ComputersDelegate : public RowDelegate
{
    Q_OBJECT

public:
    explicit ComputersDelegate(const ComputersModel &model, QObject *parent = nullptr);

    ComputersView view() const { return m_view; }
    void setView(ComputersView view) { m_view = view; }

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    bool hasCharts(int viewWidth, const RowStyle &style) const;
    int linesOfShares(int viewWidth, const RowStyle &style) const;

    const ComputersModel &m_model;
    ComputersView m_view = ComputersView::History;
};

} // namespace highraven
