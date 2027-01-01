#include "ui/rows/SessionColumnView.h"

#include "mirante/look/PlainText.h"
#include "ui/data/SessionColumnModel.h"
#include "ui/rows/RowDelegate.h"

#include <QCursor>
#include <QDragEnterEvent>
#include <QFocusEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollBar>
#include <QToolTip>

#include <algorithm>

namespace highraven
{

SessionColumnView::SessionColumnView(SessionColumnModel *model, RowDelegate *delegate,
                                     QWidget *parent)
    : RowListView(model, delegate, parent), m_column(model), m_rowDelegate(delegate)
{
}

bool SessionColumnView::isHeading(const QModelIndex &index) const
{
    return index.isValid() && index.row() == 0 && m_column->showsHeading();
}

bool SessionColumnView::isStrip() const
{
    const SessionRow *heading = m_column->showsHeading() ? m_column->at(0) : nullptr;
    return heading && heading->isCollapsed;
}

int SessionColumnView::headingHeight() const
{
    if (!m_column->showsHeading())
        return 0;
    return m_rowDelegate->heightOf(m_column->index(0), width(), m_rowDelegate->styleOf(*this));
}

QRect SessionColumnView::headingRect() const
{
    QRect rect = viewport()->rect();
    if (!isStrip())
        rect.setHeight(headingHeight());
    return rect;
}

QModelIndex SessionColumnView::rowBeside(int y, bool isHeading) const
{
    const int count = m_column->rowCount();
    if (isHeading || count < 2)
        return m_column->index(0);
    const int bottom = std::max(headingHeight(), viewport()->height() - 1);
    const QModelIndex index = indexAt(QPoint(1, std::clamp(y, headingHeight(), bottom)));
    return index.isValid() ? index : m_column->index(count - 1);
}

QRect SessionColumnView::visualRect(const QModelIndex &index) const
{
    return isHeading(index) ? headingRect() : RowListView::visualRect(index);
}

QModelIndex SessionColumnView::indexAt(const QPoint &position) const
{
    return headingRect().contains(position) ? m_column->index(0) : RowListView::indexAt(position);
}

void SessionColumnView::scrollTo(const QModelIndex &index, ScrollHint hint)
{
    if (!index.isValid())
        return;
    if (isHeading(index)) {
        verticalScrollBar()->setValue(0);
        return;
    }
    RowListView::scrollTo(index, hint);
    // The heading covers the top.
    if (const int hidden = topOfRows() - visualRect(index).top(); hidden > 0)
        verticalScrollBar()->setValue(verticalScrollBar()->value() - hidden);
}

// By the rows and not by their places: the heading is drawn at another place than its own.
void SessionColumnView::setSelection(const QRect &rect, QItemSelectionModel::SelectionFlags command)
{
    if (state() == DragSelectingState) {
        RowListView::setSelection(rect, command);
    } else if (command.testFlag(QItemSelectionModel::Current)) {
        emit rangeWanted(command);
    } else {
        QItemSelection selection;
        if (const QModelIndex index = indexAt(rect.center()); index.isValid())
            selection.select(index, index);
        selectionModel()->select(selection, command);
    }
}

void SessionColumnView::keyPressEvent(QKeyEvent *event)
{
    const bool isRight = event->key() == Qt::Key_Right;
    // On macOS the arrow keys count as keys of the number pad.
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
    const bool extends = modifiers == Qt::ShiftModifier;
    const QModelIndex current = currentIndex();
    // The current row can be in another tab.
    if ((!isRight && event->key() != Qt::Key_Left) ||
        (!current.isValid() && m_column->showsHeading()) ||
        (modifiers != Qt::NoModifier && !extends)) {
        RowListView::keyPressEvent(event);
        return;
    }
    const SessionRow *row = m_column->at(current);
    if (!extends && row && !isHeading(current) && row->isGroup && row->isCollapsed == isRight)
        emit expandRequested(current, isRight);
    else
        emit sidewaysPressed(isRight ? 1 : -1, extends);
}

void SessionColumnView::focusInEvent(QFocusEvent *event)
{
    if (currentIndex().isValid() || !m_column->isAnyCurrent()) {
        RowListView::focusInEvent(event);
        return;
    }
    // A view without a current row would take its first one, and it would no longer be the one in
    // the other column.
    QAbstractScrollArea::focusInEvent(event);
    viewport()->update();
}

void SessionColumnView::scrollContentsBy(int dx, int dy)
{
    RowListView::scrollContentsBy(dx, dy);
    viewport()->update(); // the heading was moved with the rows
}

void SessionColumnView::paintEvent(QPaintEvent *event)
{
    if (m_column->rowCount() == 0)
        return;
    const QRect heading = headingRect();
    if (const QRegion rows = event->region() - heading; !rows.isEmpty()) {
        QPaintEvent rest(rows);
        RowListView::paintEvent(&rest);
    }
    QPainter painter(viewport());
    if (event->region().intersects(heading))
        paintHeading(painter);
    if (m_isDropTarget) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.drawRect(viewport()->rect().adjusted(1, 1, -1, -1));
    }
}

void SessionColumnView::paintHeading(QPainter &painter)
{
    const QModelIndex index = m_column->index(0);
    const QRect rect = headingRect();
    painter.fillRect(rect, palette().color(QPalette::Base)); // a row can be under it
    QStyleOptionViewItem option;
    initViewItemOption(&option);
    option.state.setFlag(QStyle::State_Selected, selectionModel()->isSelected(index));
    option.state.setFlag(QStyle::State_HasFocus, hasFocus() && currentIndex() == index);
    option.state.setFlag(QStyle::State_MouseOver,
                         viewport()->underMouse() &&
                             rect.contains(viewport()->mapFromGlobal(QCursor::pos())));
    option.rect = rect;
    painter.save();
    if (isStrip()) { // read from the top down
        painter.translate(rect.width(), 0);
        painter.rotate(90);
        option.rect = QRect(0, 0, rect.height(), rect.width());
    }
    m_rowDelegate->paint(&painter, option, index);
    painter.restore();
}

bool SessionColumnView::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::ToolTip && isStrip()) {
        const QString text = m_column->index(0).data(Qt::AccessibleTextRole).toString();
        QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(),
                           mirante::plainToolTip(text), viewport());
        return true;
    }
    return RowListView::viewportEvent(event);
}

void SessionColumnView::setDropTarget(bool isTarget)
{
    if (isTarget == m_isDropTarget)
        return;
    m_isDropTarget = isTarget;
    viewport()->update();
}

void SessionColumnView::dragEnterEvent(QDragEnterEvent *event)
{
    // Where the whole column is one place to drop, the mark is around all of it.
    setDropIndicatorShown(!m_column->flags({}).testFlag(Qt::ItemIsDropEnabled));
    RowListView::dragEnterEvent(event);
}

void SessionColumnView::dragMoveEvent(QDragMoveEvent *event)
{
    RowListView::dragMoveEvent(event);
    setDropTarget(event->isAccepted() && !showDropIndicator());
}

void SessionColumnView::dragLeaveEvent(QDragLeaveEvent *event)
{
    setDropTarget(false);
    RowListView::dragLeaveEvent(event);
}

void SessionColumnView::dropEvent(QDropEvent *event)
{
    setDropTarget(false);
    RowListView::dropEvent(event);
}

} // namespace highraven
