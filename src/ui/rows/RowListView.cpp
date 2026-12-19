#include "ui/rows/RowListView.h"

#include "ui/data/RowModel.h"
#include "ui/rows/RowDelegate.h"

#include <QDesktopServices>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QScrollBar>

#include <utility>

namespace highraven
{

RowListView::RowListView(RowModel *model, RowDelegate *delegate, QWidget *parent)
    : QListView(parent),
      m_model(model),
      m_delegate(delegate),
      m_openLink([](const QUrl &url) { QDesktopServices::openUrl(url); })
{
    setModel(model);
    setItemDelegate(delegate);
    setFrameShape(QFrame::NoFrame);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setResizeMode(QListView::Adjust);
    setMouseTracking(true); // for the links, and the row under the mouse
    viewport()->setAttribute(Qt::WA_Hover);

    connect(model, &RowModel::aboutToUpdate, this, &RowListView::remember);
    connect(model, &QAbstractItemModel::modelReset, this, [this] { m_wasReset = true; });
    connect(model, &RowModel::updated, this, &RowListView::restore);
}

void RowListView::remember()
{
    m_wasReset = false;
    m_topKey.clear();
    m_selectedKeys.clear();
    m_currentKey = m_model->keyAt(currentIndex().row());
    const QModelIndexList selected = selectionModel()->selectedIndexes();
    for (const QModelIndex &index : selected)
        m_selectedKeys << m_model->keyAt(index.row());
    if (verticalScrollBar()->value() > 0) {
        if (const QModelIndex top = indexAt(QPoint(1, 0)); top.isValid()) {
            m_topKey = m_model->keyAt(top.row());
            m_topOffset = visualRect(top).top();
        }
    }
}

void RowListView::restore()
{
    if (m_wasReset) { // the view has forgotten both
        QItemSelection selection;
        for (const QString &key : std::as_const(m_selectedKeys)) {
            if (const int row = m_model->rowOf(key); row >= 0)
                selection.select(m_model->index(row), m_model->index(row));
        }
        if (const int row = m_currentKey.isEmpty() ? -1 : m_model->rowOf(m_currentKey); row >= 0)
            selectionModel()->setCurrentIndex(m_model->index(row), QItemSelectionModel::NoUpdate);
        selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
    }
    if (m_topKey.isEmpty())
        return;
    const int row = m_model->rowOf(std::exchange(m_topKey, {}));
    if (row < 0)
        return;
    executeDelayedItemsLayout();
    QScrollBar *bar = verticalScrollBar();
    bar->setValue(bar->value() + visualRect(m_model->index(row)).top() - m_topOffset);
}

QUrl RowListView::linkAt(const QPoint &position) const
{
    const QModelIndex index = indexAt(position);
    if (!index.isValid())
        return {};
    const auto part = m_delegate->partAt(index, visualRect(index), position, *this);
    return part ? part->link : QUrl();
}

void RowListView::mousePressEvent(QMouseEvent *event)
{
    m_pressedLink =
        event->button() == Qt::LeftButton ? linkAt(event->position().toPoint()) : QUrl();
    QListView::mousePressEvent(event);
}

void RowListView::mouseReleaseEvent(QMouseEvent *event)
{
    QListView::mouseReleaseEvent(event);
    const QUrl link = std::exchange(m_pressedLink, {});
    if (!link.isEmpty() && event->button() == Qt::LeftButton &&
        linkAt(event->position().toPoint()) == link)
        m_openLink(link);
}

void RowListView::mouseMoveEvent(QMouseEvent *event)
{
    QListView::mouseMoveEvent(event);
    if (event->buttons() == Qt::NoButton) {
        viewport()->setCursor(linkAt(event->position().toPoint()).isEmpty()
                                  ? Qt::ArrowCursor
                                  : Qt::PointingHandCursor);
    }
}

void RowListView::mouseDoubleClickEvent(QMouseEvent *event)
{
    QListView::mouseDoubleClickEvent(event);
    const QPoint position = event->position().toPoint();
    if (event->button() != Qt::LeftButton || !linkAt(position).isEmpty())
        return;
    if (const QModelIndex index = indexAt(position); index.isValid())
        emit rowOpened(index);
}

void RowListView::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
        currentIndex().isValid()) {
        emit returnPressed(currentIndex());
        return;
    }
    if ((event->key() == Qt::Key_Right || event->key() == Qt::Key_Left) &&
        event->modifiers() == Qt::NoModifier && currentIndex().isValid()) {
        emit expandRequested(currentIndex(), event->key() == Qt::Key_Right);
        return;
    }
    QListView::keyPressEvent(event);
}

void RowListView::resizeEvent(QResizeEvent *event)
{
    QListView::resizeEvent(event);
    // A list that goes down is laid out again by Qt only when its height changes. Here the height
    // of a row can depend on the width, and the rows would be drawn over each other.
    if (event->size().width() != event->oldSize().width())
        scheduleDelayedItemsLayout();
}

} // namespace highraven
