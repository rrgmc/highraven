#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/data/SessionContext.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDrawing.h"

#include <QRect>
#include <QScrollArea>
#include <QStringList>

#include <optional>
#include <vector>

namespace highraven
{

class CountItem;
class SessionCounts;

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
        QStringList around; // the names of the groups that it is in, outermost first
        QRect rect;
    };
    struct Arranged {
        std::vector<Placed> items;
        std::vector<QRect> cards;
        std::vector<QRect> lines;   // between the names of a list
        std::vector<QPoint> blanks; // of a table: no session there
        QSize size;
    };

    CountsBoard(const SessionCounts &counts, const SessionContext &context,
                QWidget *parent = nullptr);

    void setView(CountsView view);
    // The text in the boxes, which is at the left otherwise.
    void setCentered(bool centered);
    bool isCentered() const { return m_isCentered; }
    // The counts, or the colors of the groups, have changed.
    void showAgain();

    const Arranged &arranged() const { return m_arranged; }
    const RowStyle &rowStyle() const;

    QSize minimumSizeHint() const override { return {60, 40}; }
    QSize sizeHint() const override { return {320, 240}; }

signals:
    // The context menu of a group.
    void menuWanted(const highraven::SessionRow &group, const QPoint &position);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    class Content;

    const SessionCounts &m_counts;
    const SessionContext &m_context;
    CountsView m_view = CountsView::Boxes;
    bool m_isCentered = false;
    mutable std::optional<RowStyle> m_style;
    Arranged m_arranged;
    Content *m_content = nullptr;
    std::vector<CountItem *> m_items; // those too many are hidden
};

} // namespace highraven
