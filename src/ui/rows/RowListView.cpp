#include "ui/rows/RowListView.h"

#include "ui/data/RowModel.h"
#include "ui/rows/RowDelegate.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QKeyEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <set>
#include <utility>

namespace highraven
{

namespace
{

using namespace std::chrono_literals;

constexpr std::chrono::milliseconds kFlash = 1600ms; // both times: slow enough for everyone's eyes
constexpr std::chrono::milliseconds kFlashStep = 40ms;
constexpr qreal kFlashPeak = 0.5; // of the color, so that the row stays readable

} // namespace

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
    delegate->setFlash([this](const QModelIndex &index) { return flashOf(index); });
    m_flashSteps.setInterval(kFlashStep);
    connect(&m_flashSteps, &QTimer::timeout, this, &RowListView::stepFlash);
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

void RowListView::flash(const QStringList &keys, const QColor &color)
{
    if (!isVisible())
        return;
    m_flashing = QSet<QString>(keys.begin(), keys.end());
    m_flashColor = color.isValid() ? color : palette().color(QPalette::Active, QPalette::Highlight);
    m_flashStart = SteadyClock::now();
    m_flashSteps.start();
    viewport()->update(); // also those of the last time
}

QColor RowListView::flashOf(const QModelIndex &index) const
{
    if (m_flashing.isEmpty() || !m_flashing.contains(m_model->keyAt(index.row())))
        return {};
    const qreal at = std::chrono::duration<qreal>(SteadyClock::now() - m_flashStart) / kFlash;
    if (at >= 1)
        return {};
    const qreal wave = busymotion::isOn() ? std::pow(std::sin(2 * std::numbers::pi * at), 2) : 1;
    QColor color = m_flashColor;
    color.setAlphaF(float(kFlashPeak * wave));
    return color;
}

void RowListView::stepFlash()
{
    const QSet<QString> rows = m_flashing;
    if (SteadyClock::now() - m_flashStart >= kFlash) {
        m_flashing.clear();
        m_flashSteps.stop();
    }
    for (const QString &key : rows) {
        if (const int row = m_model->rowOf(key); row >= 0)
            viewport()->update(visualRect(m_model->index(row)));
    }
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
    const int inSight = topInSight();
    if (m_page ? inSight > 0 : verticalScrollBar()->value() > 0) {
        if (const QModelIndex top = indexAt(QPoint(1, inSight + topOfRows())); top.isValid()) {
            m_topKey = m_model->keyAt(top.row());
            m_topOffset = visualRect(top).top() - inSight;
        }
    }
}

void RowListView::setPage(QScrollArea *page)
{
    m_page = page;
    setVerticalScrollBarPolicy(page ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    if (!page) {
        setMinimumHeight(0);
        setMaximumHeight(QWIDGETSIZE_MAX);
    }
    scheduleDelayedItemsLayout();
}

int RowListView::topInSight() const
{
    return m_page ? viewport()->mapFrom(m_page->viewport(), QPoint()).y() : 0;
}

QScrollBar *RowListView::scrollingBar() const
{
    return m_page ? m_page->verticalScrollBar() : verticalScrollBar();
}

void RowListView::settle()
{
    executeDelayedItemsLayout();
    if (!m_page)
        return;
    // Otherwise the page learns of another height only later, from inside to outside.
    for (QWidget *around = parentWidget(); around && around != m_page->viewport();
         around = around->parentWidget()) {
        if (around->layout())
            around->layout()->activate();
    }
    QEvent changed(QEvent::LayoutRequest);
    QCoreApplication::sendEvent(m_page->widget(), &changed);
}

void RowListView::updateGeometries()
{
    QListView::updateGeometries();
    if (m_page)
        setFixedHeight(std::max(contentsSize().height(), minimumSizeHint().height()));
}

void RowListView::scrollTo(const QModelIndex &index, ScrollHint hint)
{
    if (!m_page) {
        QListView::scrollTo(index, hint);
        return;
    }
    if (!index.isValid() || !isVisible())
        return;
    settle();
    const QRect row = visualRect(index).translated(0, -topInSight());
    const int height = m_page->viewport()->height();
    int by = 0;
    if (row.top() < 0 || row.height() > height)
        by = row.top();
    else if (row.bottom() >= height)
        by = row.bottom() + 1 - height;
    scrollingBar()->setValue(scrollingBar()->value() + by);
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
    settle();
    QScrollBar *bar = scrollingBar();
    bar->setValue(bar->value() + visualRect(m_model->index(row)).top() - topInSight() -
                  m_topOffset);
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
    if (m_page && (event->key() == Qt::Key_PageUp || event->key() == Qt::Key_PageDown)) {
        event->ignore(); // a page of its own is all of it: they scroll the page around it
        return;
    }
    const QPersistentModelIndex before = currentIndex();
    QListView::keyPressEvent(event);
    if (currentIndex().isValid() && currentIndex() != before)
        emit currentMoved(currentIndex());
}

void RowListView::wheelEvent(QWheelEvent *event)
{
    if (m_page)
        event->ignore(); // for the page around it
    else
        QListView::wheelEvent(event);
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
    if (m_dots.paintStep(event->region(), m_delegate->styleOf(*this)))
        return;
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
