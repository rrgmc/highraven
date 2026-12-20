#pragma once

#include "ui/data/HoursModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of the hours: an hour's heading with its working time, or a session's part in it.
class HoursDelegate : public RowDelegate
{
    Q_OBJECT

public:
    explicit HoursDelegate(const HoursModel &model, QObject *parent = nullptr);

    // Those that show beside the project.
    void setColumns(const QList<GroupLevel> &columns) { m_columns = columns; }

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    const HoursModel &m_model;
    QList<GroupLevel> m_columns;
};

} // namespace highraven
