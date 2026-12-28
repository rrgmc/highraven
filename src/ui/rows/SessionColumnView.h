#pragma once

#include "ui/rows/RowListView.h"

#include <QItemSelectionModel>

namespace highraven
{

class SessionColumnModel;

// One column of SessionColumns. Its first row, the heading of the group, stays at the top while the
// others scroll under it. A collapsed group is a narrow strip, with its heading turned on its side.
// In a tab there is no heading.
class SessionColumnView : public RowListView
{
    Q_OBJECT

public:
    SessionColumnView(SessionColumnModel *model, RowDelegate *delegate, QWidget *parent = nullptr);

    bool isStrip() const;
    int headingHeight() const; // the width of a strip, too; 0 in a tab
    // The row beside one at this height in another column. Under the heading, unless that is asked
    // for or there is nothing else.
    QModelIndex rowBeside(int y, bool isHeading) const;

    QRect visualRect(const QModelIndex &index) const override;
    QModelIndex indexAt(const QPoint &position) const override;
    void scrollTo(const QModelIndex &index, ScrollHint hint = EnsureVisible) override;
    void selectAll() override { emit allWanted(); }

signals:
    // The left or the right key, on a row that it does not close or open.
    void sidewaysPressed(int step, bool extends);
    // From where the selection began to the current row, which can be in another column each.
    void rangeWanted(QItemSelectionModel::SelectionFlags command);
    void allWanted();

protected:
    int topOfRows() const override { return isStrip() ? 0 : headingHeight(); }
    void setSelection(const QRect &rect, QItemSelectionModel::SelectionFlags command) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    bool viewportEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    bool isHeading(const QModelIndex &index) const;
    QRect headingRect() const;
    void paintHeading(QPainter &painter);
    void setDropTarget(bool isTarget);

    const SessionColumnModel *m_column;
    const RowDelegate *m_rowDelegate;
    bool m_isDropTarget = false; // all of the column, and not one group in it
};

} // namespace highraven
