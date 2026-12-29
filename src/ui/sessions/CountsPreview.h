#pragma once

#include "protocol/PillLook.h"
#include "ui/data/GroupColors.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionCounts.h"

#include <QWidget>

namespace highraven
{

class CountsBoard;

// How the session counts look with these groups and this view: the counts of a few invented
// sessions, drawn by the code of the real panel. Nothing in it can be clicked.
class CountsPreview : public QWidget
{
    Q_OBJECT

public:
    // The groups have the colors, and the levels of attention the names, that they have there.
    explicit CountsPreview(const CollectorData &collector, QWidget *parent = nullptr);

    void showCounts(const SessionCountsSettings &settings);

private:
    const Time m_now = currentTime();
    const AttentionChoices m_attention;
    QHash<QString, SessionPointer> m_sessions;
    Categories m_categories; // for their order
    GroupColors m_colors;
    PillLooks m_looks; // for some of what is invented, so that the icons can be seen
    CountedGroups m_groups;
    CountsBoard *m_board = nullptr;
};

} // namespace highraven
