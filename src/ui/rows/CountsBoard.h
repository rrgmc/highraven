#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDrawing.h"

#include <QColor>
#include <QRect>
#include <QScrollArea>
#include <QStringList>

#include <optional>
#include <vector>

namespace highraven
{

class CountItem;
class GroupColors;
class PillLooks;
struct CountedGroups;

// The groups of a panel with their counts, in one of the CountsViews (docs/design.md, "Session
// counts"). Every view uses the whole width.
class CountsBoard : public QScrollArea
{
    Q_OBJECT

public:
    // One thing that it shows, and where.
    struct Placed {
        enum class Shape {
            Heading, // over other headings, as wide as the board
            Name,    // of the group whose boxes follow
            Box,     // a large number over a name
            Line,    // a small number before a name
            Cell,    // a number alone, in a table
            Column   // the name of a table's column
        };
        Shape shape = Shape::Box;
        SessionRow group;
        QStringList around; // the full names of the groups that it is in, outermost first
        QRect rect;
        std::optional<PillFace> icon; // before its name, for a group that has one
    };
    struct Arranged {
        std::vector<Placed> items;
        std::vector<QRect> cards;
        std::vector<QRect> lines;   // between the names of a list
        std::vector<QPoint> blanks; // of a table: no session there
        QSize size;
    };

    // All have to outlive it.
    CountsBoard(const CountedGroups &groups, const GroupColors &colors, const PillLooks &looks,
                QWidget *parent = nullptr);

    void setView(CountsView view);
    // The text in the boxes, which is at the left otherwise.
    void setCentered(bool centered);
    // Before the names of the groups that have one.
    void setIcons(bool icons);
    CountsView view() const { return m_view; }
    bool isCentered() const { return m_isCentered; }
    bool hasIcons() const { return m_hasIcons; }
    // Whether a click on a name or a box is told, and the tooltips say what it does.
    void setClickable(bool clickable);
    bool isClickable() const { return m_isClickable; }
    // The counts, or the colors or the icons of the groups, have changed.
    void showAgain();

    const Arranged &arranged() const { return m_arranged; }
    const RowStyle &rowStyle() const;

    QSize minimumSizeHint() const override { return {60, 40}; }
    QSize sizeHint() const override { return {320, 240}; }

signals:
    // With the color that the group has here. An invalid one for all of the sessions.
    void clicked(const highraven::SessionRow &group, const QColor &color);
    // The context menu of a group.
    void menuWanted(const highraven::SessionRow &group, const QPoint &position);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    class Content;

    const CountedGroups &m_groups;
    const GroupColors &m_colors;
    const PillLooks &m_looks;
    CountsView m_view = CountsView::Boxes;
    bool m_isCentered = false;
    bool m_hasIcons = false;
    bool m_isClickable = false;
    mutable std::optional<RowStyle> m_style;
    Arranged m_arranged;
    Content *m_content = nullptr;
    std::vector<CountItem *> m_items; // those too many are hidden
};

} // namespace highraven
