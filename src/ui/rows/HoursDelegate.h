#pragma once

#include "ui/data/HoursModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/rows/FieldColumns.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of the hours: an hour's heading with its working time, or a session's part in it.
class HoursDelegate : public RowDelegate
{
    Q_OBJECT

public:
    HoursDelegate(const HoursModel &model, const SessionContext &context,
                  QObject *parent = nullptr);

    // Those that show beside the project.
    void setColumns(const QList<GroupLevel> &columns) { m_columns->setShown(columns); }

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    const HoursModel &m_model;
    FieldColumns *const m_columns;
};

} // namespace highraven
