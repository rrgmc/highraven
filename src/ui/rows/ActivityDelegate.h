#pragma once

#include "ui/data/ActivityModel.h"
#include "ui/rows/RowDelegate.h"

namespace highraven
{

// A line of the activity feed, of the notices in it, or of one session's timeline, which does not
// name the session.
class ActivityDelegate : public RowDelegate
{
    Q_OBJECT

public:
    enum class Names { Shown, Hidden };

    ActivityDelegate(const ActivityModel &model, Names names, QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

private:
    bool hasSecondLine(int viewWidth) const;
    bool showsNotices() const { return m_model.shows() == ActivityModel::Shows::Notices; }

    const ActivityModel &m_model;
    const bool m_showsNames;
};

} // namespace highraven
