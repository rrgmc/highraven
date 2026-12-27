#include "ui/rows/RowListView.h"

#include "ui/data/RowModel.h"
#include "ui/rows/RowDelegate.h"

#include <QDesktopServices>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QScrollBar>

#include <chrono>
#include <set>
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
    delegate->setPainted(
        [this](const RowDrawing &drawing, const QPoint &at) { painted(drawing, at); });
    // The painting starts it again, so a list that nobody sees does nothing.
    m_changes.setSingleShot(true);
    connect(&m_changes, &QTimer::timeout, this,
            [this] { viewport()->update(std::exchange(m_changing, {})); });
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

void RowListView::painted(const RowDrawing &drawing, const QPoint &at)
{
    m_dots.painted(drawing, at);
    if (drawing.lasts <= std::chrono::milliseconds(0))
        return;
    m_changing += QRect(at, QSize(viewport()->width(), drawing.height));
    if (!m_changes.isActive() || m_changes.remainingTimeAsDuration() > drawing.lasts)
        m_changes.start(drawing.lasts);
}

void RowListView::showTimeAgain()
{
    scheduleDelayedItemsLayout();
    viewport()->update();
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
        if (const QModelIndex top = indexAt(QPoint(1, topOfRows())); top.isValid()) {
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

void RowListView::placeAgain()
{
    remember();
    doItemsLayout();
    restore();
}

QUrl RowListView::linkAt(const QPoint &position) const
{
    const QModelIndex index = indexAt(position);
    if (!index.isValid())
        return {};
    const auto part = m_delegate->partAt(index, visualRect(index), position, *this);
    return part ? part->link : QUrl();
}

namespace
{

// A middle click, or Option-click (Alt+click elsewhere), for a touchpad that has no middle button.
// Not Ctrl/Command-click, which adds a row to the selection.
bool isMiddleClick(Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
{
    return button == Qt::MiddleButton ||
           (button == Qt::LeftButton && modifiers.testFlag(Qt::AltModifier));
}

} // namespace

// The middle button never gets to the base class, which would select the row, or begin to drag it.
void RowListView::mousePressEvent(QMouseEvent *event)
{
    if (isMiddleClick(event->button(), event->modifiers())) {
        m_middlePressed = true;
        m_middleKey = m_model->keyAt(indexAt(event->position().toPoint()).row());
        return;
    }
    m_pressedLink =
        event->button() == Qt::LeftButton ? linkAt(event->position().toPoint()) : QUrl();
    QListView::mousePressEvent(event);
}

void RowListView::mouseReleaseEvent(QMouseEvent *event)
{
    if (std::exchange(m_middlePressed, false)) {
        // By the key: the rows can move in between.
        const QString key = std::exchange(m_middleKey, {});
        const QModelIndex index = indexAt(event->position().toPoint());
        if (!key.isEmpty() && index.isValid() && m_model->keyAt(index.row()) == key)
            emit middleClicked(index, event->modifiers() & ~Qt::AltModifier);
        return;
    }
    QListView::mouseReleaseEvent(event);
    const QUrl link = std::exchange(m_pressedLink, {});
    if (!link.isEmpty() && event->button() == Qt::LeftButton &&
        linkAt(event->position().toPoint()) == link)
        m_openLink(link);
}

void RowListView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_middlePressed)
        return;
    QListView::mouseMoveEvent(event);
    if (event->buttons() == Qt::NoButton) {
        viewport()->setCursor(linkAt(event->position().toPoint()).isEmpty()
                                  ? Qt::ArrowCursor
                                  : Qt::PointingHandCursor);
    }
}

void RowListView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (isMiddleClick(event->button(), event->modifiers()))
        return; // the first click has done it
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
    const QPersistentModelIndex before = currentIndex();
    QListView::keyPressEvent(event);
    if (currentIndex().isValid() && currentIndex() != before)
        emit currentMoved(currentIndex());
}

void RowListView::scrollContentsBy(int dx, int dy)
{
    QListView::scrollContentsBy(dx, dy);
    m_dots.moved(); // what stays in sight is not painted again by this
    if (!m_changing.isEmpty()) {
        m_changing = {};
        viewport()->update();
    }
}

// QListView paints every row between the first and the last place that changed. The dots of a few
// rows are such places, many times a second, and most rows between them have none.
void RowListView::paintEvent(QPaintEvent *event)
{
    if (event->region().rectCount() < 2) {
        QListView::paintEvent(event);
        return;
    }
    std::set<int> rows;
    for (const QRect &place : event->region()) {
        const int first = indexAt(place.topLeft()).row();
        const int last = indexAt(place.bottomLeft()).row();
        if (first < 0 || last < 0) { // past the end
            QListView::paintEvent(event);
            return;
        }
        for (int row = first; row <= last; ++row)
            rows.insert(row);
    }
    // Each only once: a second time would double what is half transparent.
    for (const int row : rows) {
        QPaintEvent one(visualRect(model()->index(row, 0)));
        QListView::paintEvent(&one);
    }
}

void RowListView::timerEvent(QTimerEvent *event)
{
    if (!m_dots.tick(event))
        QListView::timerEvent(event);
}

void RowListView::resizeEvent(QResizeEvent *event)
{
    QListView::resizeEvent(event);
    // The height of a row goes by the width, and a list from top to bottom places its rows again
    // only for another height of its own.
    if (event->size().width() != event->oldSize().width())
        scheduleDelayedItemsLayout();
}

} // namespace highraven
