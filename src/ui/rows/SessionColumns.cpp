#include "ui/rows/SessionColumns.h"

#include "mirante/look/Colors.h"
#include "mirante/look/TabList.h"
#include "ui/data/SessionColumnModel.h"
#include "ui/data/SessionContext.h"
#include "ui/rows/GroupTabBar.h"
#include "ui/rows/SessionColumnView.h"
#include "ui/rows/SessionDelegate.h"

#include <QDropEvent>
#include <QPainter>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTimerEvent>

#include <algorithm>
#include <chrono>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr int kGap = 1;       // a line between two columns
constexpr int kTabList = 18;  // the button that lists all tabs
constexpr int kDragEdge = 36; // how near to an end a drag scrolls
constexpr int kDragStep = 12;
constexpr auto kDragPause = 20ms;

} // namespace

struct SessionColumns::Link {
    QItemSelectionModel &whole;
    QString anchor;        // the key of the row where a range begins
    bool isTaking = false; // the columns take what the whole list has, and tell it nothing
    bool areTabs = false;
};

// The selection of one column's view. What the user does in it is done to that of the whole list,
// which then tells every column its part.
class SessionColumns::ColumnSelection : public QItemSelectionModel
{
public:
    ColumnSelection(SessionColumnModel *model, Link &link)
        : QItemSelectionModel(model), m_link(link)
    {
    }

    using QItemSelectionModel::select;

    void select(const QItemSelection &selection, SelectionFlags command) override
    {
        if (m_link.isTaking) {
            QItemSelectionModel::select(selection, command);
            return;
        }
        if (command == NoUpdate)
            return;
        QItemSelection whole;
        for (const QItemSelectionRange &range : selection) {
            if (range.isValid())
                whole.select(inWhole(range.topLeft()), inWhole(range.bottomRight()));
        }
        if (!command.testFlag(Current) && !whole.isEmpty())
            m_link.anchor =
                static_cast<const RowModel *>(m_link.whole.model())->keyAt(whole.first().top());
        // Nothing is added to what is selected out of sight, in another tab.
        if (m_link.areTabs && !hasSelection())
            command |= Clear;
        m_link.whole.select(whole, command);
    }

    void setCurrentIndex(const QModelIndex &index, SelectionFlags command) override
    {
        if (m_link.isTaking) {
            QItemSelectionModel::setCurrentIndex(index, command);
            return;
        }
        select(index, command);
        m_link.whole.setCurrentIndex(inWhole(index), NoUpdate);
    }

    void clearCurrentIndex() override
    {
        if (m_link.isTaking)
            QItemSelectionModel::clearCurrentIndex();
        else
            m_link.whole.clearCurrentIndex();
    }

private:
    Link &m_link;
};

// What the columns are on, which shows as the lines between them.
class SessionColumns::Ground : public QWidget
{
public:
    using QWidget::QWidget;
    int used = 0; // the width that the columns have

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        const QColor base = palette().color(QPalette::Base);
        painter.fillRect(rect(), base);
        painter.fillRect(QRect(0, 0, used, height()),
                         mirante::colors::mix(base, palette().color(QPalette::Text), 0.18));
    }
};

// The row of the tabs. They can be narrower than it.
class SessionColumns::Strip : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        GroupTabBar::paintBand(painter, rect(), palette());
    }
};

SessionColumns::SessionColumns(SessionListModel &whole, QItemSelectionModel &selection,
                               const SessionContext &context, QWidget *parent)
    : QScrollArea(parent),
      m_whole(whole),
      m_selection(selection),
      m_context(context),
      m_link(new Link{selection, {}, false, false}),
      m_ground(new Ground),
      m_strip(new Strip(this)),
      m_tabs(new GroupTabBar(whole, context, m_strip)),
      m_tabList(new mirante::TabList(m_tabs, m_strip))
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::NoFocus); // the columns have it
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWidget(m_ground);
    m_strip->hide();

    connect(m_tabs, &QTabBar::currentChanged, this, [this](int tab) {
        goToTab(size_t(tab));
        chooseTab(m_columns[size_t(tab)].view);
    });
    // Also when it was in front already, in place of the chosen one.
    connect(m_tabs, &QTabBar::tabBarClicked, this, [this](int tab) {
        if (tab >= 0 && tab == m_tabs->currentIndex())
            chooseTab(m_columns[size_t(tab)].view);
    });
    connect(m_tabs, &GroupTabBar::menuWanted, this, &SessionColumns::tabMenuWanted);
    connect(m_tabList, &mirante::TabList::neededChanged, this, &SessionColumns::placeTabs);
    connect(&whole, &RowModel::aboutToUpdate, this, [this] { m_isChanging = true; });
    // After every look at the sessions, also when only the settings are new.
    connect(&whole, &SessionListModel::countsChanged, this, &SessionColumns::takeRows);
    connect(&selection, &QItemSelectionModel::selectionChanged, this,
            &SessionColumns::takeSelection);
    connect(&selection, &QItemSelectionModel::currentChanged, this, &SessionColumns::takeCurrent);
}

SessionColumns::~SessionColumns()
{
    // Before the link that they use. The focus can go from one to the next meanwhile.
    m_link->isTaking = true;
    for (const std::vector<Column> &columns : {m_columns, m_spare}) {
        for (const Column &column : columns)
            delete column.view;
    }
}

QModelIndex SessionColumns::inWhole(const QModelIndex &index)
{
    const auto *column = qobject_cast<const SessionColumnModel *>(index.model());
    return column ? column->inWhole(index) : index;
}

std::vector<SessionColumnView *> SessionColumns::columns() const
{
    std::vector<SessionColumnView *> views;
    for (const Column &column : m_columns)
        views.push_back(column.view);
    return views;
}

SessionColumns::Column SessionColumns::make()
{
    if (!m_spare.empty()) {
        const Column column = m_spare.back();
        m_spare.pop_back();
        return column;
    }
    Column column;
    column.model = new SessionColumnModel(m_whole, m_selection);
    column.view = new SessionColumnView(column.model, new SessionDelegate(*column.model, m_context),
                                        m_ground);
    SessionColumnView *view = column.view;
    column.model->setParent(view);
    view->itemDelegate()->setParent(view);
    delete view->selectionModel(); // its own, which it no longer needs
    column.selection = new ColumnSelection(column.model, *m_link);
    column.selection->setParent(view);
    view->setSelectionModel(column.selection);
    view->setObjectName(u"sessionColumn"_s);
    view->hide();
    view->viewport()->installEventFilter(this);
    connect(column.model, &SessionRowModel::lookChanged, view, &RowListView::placeAgain);
    connect(view, &SessionColumnView::sidewaysPressed, this,
            [this, view](int step, bool extends) { goSideways(view, step, extends); });
    connect(view, &SessionColumnView::rangeWanted, this, &SessionColumns::selectRange);
    connect(view, &SessionColumnView::allWanted, this, [this, model = column.model] {
        const int first = areTabs() ? model->first() : 0;
        const int count = areTabs() ? model->rowCount() : m_whole.rowCount();
        m_selection.select({m_whole.index(first), m_whole.index(first + count - 1)},
                           QItemSelectionModel::ClearAndSelect);
    });
    connect(view, &QListView::pressed, this, [this, view] { chooseTab(view); });
    connect(view, &RowListView::currentMoved, this, [this, view] { chooseTab(view); });
    emit columnMade(view);
    return column;
}

void SessionColumns::setShown(GroupView view)
{
    if (view == m_shown)
        return;
    m_shown = view;
    m_link->areTabs = areTabs();
    m_front = 0;
    m_frontPath.clear();
    m_link->anchor = m_whole.keyAt(m_selection.currentIndex().row());
    takeRows();
}

void SessionColumns::takeRows()
{
    m_isChanging = false;
    if (!isOn() && m_columns.empty())
        return;

    // What the user looks at stays where it is, also when a column comes before it.
    QString inSight;
    int offset = 0;
    size_t focused = m_columns.size();
    for (size_t i = 0; i < m_columns.size(); ++i) {
        const SessionColumnView &view = *m_columns[i].view;
        const int left = view.x() - horizontalScrollBar()->value();
        if (inSight.isEmpty() && horizontalScrollBar()->value() > 0 && left + view.width() > 0) {
            inSight = m_columns[i].path;
            offset = left;
        }
        if (view.hasFocus())
            focused = i;
    }
    const bool hadFocus = focused < m_columns.size();

    std::vector<Column> before = std::exchange(m_columns, {});
    const size_t countBefore = before.size();
    {
        const QScopedValueRollback taking(m_link->isTaking, true);
        const std::vector<SessionRow> &rows = m_whole.rows();
        const auto isHeading = [](const SessionRow &row) { return row.isGroup && row.depth == 0; };
        auto start = isOn() ? std::ranges::find_if(rows, isHeading) : rows.end();
        while (start != rows.end()) {
            const auto end = std::find_if(start + 1, rows.end(), isHeading);
            const auto known = std::ranges::find(before, start->path, &Column::path);
            Column column;
            if (known != before.end()) {
                column = *known;
                before.erase(known);
            } else {
                column = make();
                column.path = start->path;
            }
            const int heading = int(start - rows.begin());
            column.model->take(heading, int(end - start), !areTabs());
            column.view->setAccessibleName(
                m_whole.index(heading).data(Qt::AccessibleTextRole).toString());
            m_columns.push_back(column);
            start = end;
        }
    }
    if (areTabs() && !m_columns.empty()) {
        if (before.size() == countBefore) // other groups altogether
            m_front = 0;
        m_front = frontOf();
        m_frontPath = m_columns[m_front].path;
    }
    takeTabs();
    // By itself, a view would scroll to a row that is only new in its column.
    for (const Column &column : m_columns)
        column.view->setAutoScroll(false);
    takeSelection();
    takeCurrent();
    for (const Column &column : m_columns)
        column.view->setAutoScroll(true);
    arrange();
    if (const auto known = std::ranges::find(m_columns, inSight, &Column::path);
        !inSight.isEmpty() && known != m_columns.end())
        horizontalScrollBar()->setValue(known->view->x() - offset);

    // As in one list, the keys go on with the current row, also when it is in another column now.
    // From a tab they do not follow it.
    if (hadFocus && !m_columns.empty()) {
        const Column *current =
            areTabs() ? &m_columns[m_front] : columnOf(m_selection.currentIndex().row());
        if (!current)
            current = &m_columns[std::min(focused, m_columns.size() - 1)];
        current->view->setFocus();
    }
    const QScopedValueRollback taking(m_link->isTaking, true);
    for (Column &gone : before) {
        gone.view->hide();
        gone.model->clear();
        gone.view->verticalScrollBar()->setValue(0);
        gone.path.clear();
        m_spare.push_back(gone);
    }
}

size_t SessionColumns::frontOf() const
{
    for (const QString &path : {m_whole.settings().groupTab, m_frontPath}) {
        const auto found = std::ranges::find(m_columns, path, &Column::path);
        if (found != m_columns.end())
            return size_t(found - m_columns.begin());
    }
    return std::min(m_front, m_columns.size() - 1);
}

void SessionColumns::takeTabs()
{
    const bool areShown = areTabs() && !m_columns.empty();
    std::vector<int> headings;
    if (areShown) {
        for (const Column &column : m_columns)
            headings.push_back(column.model->heading());
        m_tabs->setFont(m_columns.front().view->font()); // as the headings of a list
    }
    m_tabs->take(headings, areShown ? int(m_front) : -1);
    m_strip->setVisible(areShown);
    placeTabs();
}

void SessionColumns::placeTabs()
{
    const QSize tabs = m_tabs->sizeHint();
    const int height = m_strip->isHidden() ? 0 : tabs.height();
    const int list = m_tabList->isHidden() ? 0 : kTabList;
    m_strip->setGeometry(0, 0, width(), height);
    // No wider than they need: with more room, the style of macOS puts them in the middle.
    m_tabs->setGeometry(0, 0, std::min(tabs.width(), width() - list), height);
    m_tabList->setGeometry(width() - list, (height - list) / 2, list, list);
    setViewportMargins(0, height, 0, 0);
}

void SessionColumns::goToTab(size_t at)
{
    if (!areTabs() || at >= m_columns.size() || at == m_front)
        return;
    const bool hadFocus = m_columns[m_front].view->hasFocus();
    m_front = at;
    m_frontPath = m_columns[at].path;
    takeTabs();
    arrange();
    placeFocus();
    if (hadFocus)
        m_columns[at].view->setFocus();
}

void SessionColumns::chooseTab(const SessionColumnView *view)
{
    const auto at = std::ranges::find(m_columns, view, &Column::view);
    if (!areTabs() || at == m_columns.end() || at->path == m_whole.settings().groupTab)
        return;
    m_whole.setGroupTab(at->path);
    emit tabChosen();
}

void SessionColumns::takeSelection()
{
    if (!isOn() || m_isChanging)
        return;
    const QScopedValueRollback taking(m_link->isTaking, true);
    const QItemSelection selected = m_selection.selection();
    for (const Column &column : m_columns) {
        const int first = column.model->first();
        const int last = column.model->rowCount() - 1;
        QItemSelection own;
        for (const QItemSelectionRange &range : selected) {
            const int top = std::max(range.top() - first, 0);
            const int bottom = std::min(range.bottom() - first, last);
            if (top <= bottom)
                own.select(column.model->index(top), column.model->index(bottom));
        }
        column.selection->select(own, QItemSelectionModel::ClearAndSelect);
    }
}

void SessionColumns::takeCurrent()
{
    if (!isOn() || m_isChanging)
        return;
    const QScopedValueRollback taking(m_link->isTaking, true);
    const int row = m_selection.currentIndex().row();
    const Column *current = columnOf(row);
    for (const Column &column : m_columns) {
        if (&column == current)
            column.selection->setCurrentIndex(column.model->index(row - column.model->first()),
                                              QItemSelectionModel::NoUpdate);
        else
            column.selection->clearCurrentIndex();
    }
    placeFocus();
}

const SessionColumns::Column *SessionColumns::columnOf(int row) const
{
    const auto found = std::ranges::find_if(m_columns, [row](const Column &column) {
        return row >= column.model->first() &&
               row < column.model->first() + column.model->rowCount();
    });
    return found == m_columns.end() ? nullptr : &*found;
}

void SessionColumns::placeFocus()
{
    const Column *current = columnOf(m_selection.currentIndex().row());
    if (areTabs() && !m_columns.empty())
        current = &m_columns[m_front];
    if (!current && !m_columns.empty())
        current = &m_columns.front();
    for (const Column &column : m_columns)
        column.view->setFocusPolicy(&column == current ? Qt::StrongFocus : Qt::ClickFocus);
    setFocusProxy(current ? current->view : nullptr);
}

void SessionColumns::arrange()
{
    if (m_columns.empty()) {
        m_ground->used = 0;
        m_ground->resize(viewport()->size());
        m_ground->update();
        return;
    }
    if (areTabs()) {
        m_ground->used = 0;
        m_ground->resize(viewport()->size());
        SessionColumnView *front = m_columns[m_front].view;
        front->setGeometry(m_ground->rect());
        front->show();
        for (const Column &column : m_columns)
            column.view->setVisible(column.view == front);
        return;
    }
    const int room = viewport()->width();
    const int strip = m_columns.front().view->headingHeight();
    const int strips = int(std::ranges::count_if(
        m_columns, [](const Column &column) { return column.view->isStrip(); }));
    const int open = int(m_columns.size()) - strips;
    const int others = strips * strip + (int(m_columns.size()) - 1) * kGap;
    // One that has the panel to itself is as narrow as the panel.
    const int least = std::min(kLeastWidth, room);
    const int shared = std::max(room - others, open * least);
    m_ground->used = others + (open > 0 ? shared : 0);
    // The bar can come or go with this, and then the height is another one.
    m_ground->resize(std::max(m_ground->used, room), viewport()->height());
    m_ground->resize(m_ground->width(), viewport()->height());
    int left = 0;
    int placed = 0;
    for (const Column &column : m_columns) {
        int width = strip;
        if (!column.view->isStrip()) {
            width = shared * (placed + 1) / open - shared * placed / open;
            ++placed;
        }
        column.view->setGeometry(left, 0, width, m_ground->height());
        column.view->show();
        left += width + kGap;
    }
    m_ground->update();
}

void SessionColumns::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    placeTabs();
    arrange();
}

void SessionColumns::showEvent(QShowEvent *event)
{
    QScrollArea::showEvent(event);
    if (const int row = m_whole.rowOf(std::exchange(m_toReveal, {})); row >= 0)
        reveal(m_whole.index(row));
}

void SessionColumns::bringInSight(const SessionColumnView &view)
{
    if (areTabs()) {
        goToTab(size_t(std::ranges::find(m_columns, &view, &Column::view) - m_columns.begin()));
        return;
    }
    QScrollBar *bar = horizontalScrollBar();
    const int left = view.x();
    const int right = left + view.width() - viewport()->width();
    bar->setValue(std::min(std::max(bar->value(), right), left));
}

void SessionColumns::reveal(const QModelIndex &index)
{
    const Column *column = columnOf(index.row());
    if (!index.isValid() || !column)
        return;
    m_link->anchor = m_whole.keyAt(index.row());
    if (!isVisible()) {
        m_toReveal = m_link->anchor;
        return;
    }
    bringInSight(*column->view);
    if (areTabs())
        m_whole.setGroupTab(column->path);
    column->view->scrollTo(column->model->index(index.row() - column->model->first()));
}

void SessionColumns::goSideways(const SessionColumnView *from, int step, bool extends)
{
    const auto at = std::ranges::find(m_columns, from, &Column::view);
    const auto to = at - m_columns.begin() + step;
    if (at == m_columns.end() || to < 0 || to >= std::ssize(m_columns))
        return;
    if (areTabs() && extends) // it would select what is out of sight
        return;
    const Column column = m_columns[size_t(to)];
    const QModelIndex current = from->currentIndex();
    const int height = from->visualRect(current).center().y();
    if (areTabs())
        bringInSight(*column.view); // it has no size before
    const QPersistentModelIndex target =
        column.view->rowBeside(height, !areTabs() && current.row() == 0);
    if (extends) {
        m_selection.setCurrentIndex(inWhole(target), QItemSelectionModel::NoUpdate);
        selectRange(QItemSelectionModel::SelectCurrent);
    } else {
        column.selection->setCurrentIndex(target, QItemSelectionModel::ClearAndSelect);
    }
    column.view->setFocus();
    bringInSight(*column.view);
    if (target.isValid())
        emit column.view->currentMoved(target);
}

void SessionColumns::selectRange(QItemSelectionModel::SelectionFlags command)
{
    const QModelIndex current = m_selection.currentIndex();
    if (!current.isValid())
        return;
    int from = m_whole.rowOf(m_link->anchor);
    if (from < 0 || (areTabs() && columnOf(from) != columnOf(current.row()))) { // out of reach
        from = current.row();
        m_link->anchor = m_whole.keyAt(from);
    }
    // As in ColumnSelection::select().
    if (const Column *column = columnOf(current.row());
        areTabs() && column && !column->selection->hasSelection())
        command |= QItemSelectionModel::Clear;
    m_selection.select({m_whole.index(std::min(from, current.row())),
                        m_whole.index(std::max(from, current.row()))},
                       command);
}

void SessionColumns::showTimeAgain()
{
    for (const Column &column : m_columns)
        column.view->showTimeAgain();
}

void SessionColumns::repaintAll()
{
    for (const Column &column : m_columns)
        column.view->viewport()->update();
    m_tabs->update();
}

// A drag scrolls a column down by itself, and here the columns sideways.
bool SessionColumns::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::DragMove) {
        const QPoint at = static_cast<QDropEvent *>(event)->position().toPoint();
        dragAt(static_cast<QWidget *>(watched)->mapTo(m_ground, at).x() -
               horizontalScrollBar()->value());
    } else if (event->type() == QEvent::DragLeave || event->type() == QEvent::Drop) {
        m_dragScroll.stop();
    }
    return QScrollArea::eventFilter(watched, event);
}

void SessionColumns::dragAt(int x)
{
    m_dragStep = x < kDragEdge ? -kDragStep : x >= viewport()->width() - kDragEdge ? kDragStep : 0;
    if (m_dragStep == 0)
        m_dragScroll.stop();
    else if (!m_dragScroll.isActive())
        m_dragScroll.start(kDragPause, this);
}

void SessionColumns::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_dragScroll.timerId()) {
        QScrollArea::timerEvent(event);
        return;
    }
    QScrollBar *bar = horizontalScrollBar();
    const int before = bar->value();
    bar->setValue(before + m_dragStep);
    if (bar->value() == before)
        m_dragScroll.stop();
}

} // namespace highraven
