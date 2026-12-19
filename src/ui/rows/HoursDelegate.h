#pragma once

#include "ui/data/HoursModel.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of the hours: an hour's heading with its working time, or a session's part in it.
class HoursDelegate : public RowDelegate
{
    Q_OBJECT

public:
    explicit HoursDelegate(const HoursModel &model, QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    const HoursModel &m_model;
};

} // namespace highraven
