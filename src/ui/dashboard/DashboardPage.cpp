#include "ui/dashboard/DashboardPage.h"

#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/LayoutEditor.h"
#include "ui/dashboard/PanelCellFactory.h"
#include "ui/data/CollectorData.h"
#include "ui/layout/CellFrame.h"
#include "ui/layout/LayoutView.h"
#include "ui/layout/LockState.h"
#include "ui/panels/PanelType.h"

#include <QApplication>
#include <QPaintEvent>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>
#include <vector>

namespace highraven
{

namespace
{

constexpr int margin = 6;

bool isEmptyCell(const LayoutView &view, const QWidget *cell)
{
    const std::optional<NodePath> path = cell ? view.pathOf(cell) : std::nullopt;
    const LayoutNode *node = path ? layout::nodeAt(view.tree(), *path) : nullptr;
    return node && node->kind == LayoutNode::Kind::Cell && !node->panel;
}

} // namespace

DashboardPage::DashboardPage(const DashboardServices &services, const QString &dashboard,
                             QWidget *parent)
    : QWidget(parent),
      m_services(services),
      m_dashboard(dashboard),
      m_factory(std::make_unique<PanelCellFactory>(services.store, services.registry, services.data,
                                                   dashboard)),
      m_view(new LayoutView(m_factory.get(), this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setSpacing(0);
    layout->addWidget(m_view);

    if (const LayoutNode *tree = services.store.layout(dashboard))
        m_view->setTree(*tree);
    m_view->setEditMode(services.locks.isUnlocked(dashboard));
    services.editor.attach(m_view, dashboard,
                           {[this](QWidget *cell) { toggleMaximized(cell); },
                            [this](QWidget *cell) { return isCellMaximized(cell); },
                            [this] {
                                return m_services.data && m_services.data->hidesTitleBars();
                            }});

    connect(&services.store, &DashboardStore::layoutChanged, this, [this](const QString &id) {
        const LayoutNode *tree = id == m_dashboard ? m_services.store.layout(id) : nullptr;
        if (!tree)
            return;
        if (m_maximized && !layout::sameShape(m_view->tree(), *tree))
            restore();
        m_view->setTree(*tree);
        showFocus();
        m_factory->tellPanels(); // last, as a panel may change its settings now
    });
    connect(&services.locks, &LockState::changed, this, [this](const QString &id, bool unlocked) {
        if (id != m_dashboard)
            return;
        // The whole layout is what gets edited.
        if (unlocked)
            restore();
        m_view->setEditMode(unlocked);
    });

    // Editing goes with a panel that is dragged here. Such a drag starts only from a dashboard that
    // is being edited.
    connect(m_view, &LayoutView::draggedOverLocked, this,
            [this] { m_services.locks.setUnlocked(m_dashboard, true); });

    connect(m_factory.get(), &PanelCellFactory::panelPicked, this,
            [this](QWidget *cell, const QString &type) {
                m_focused = cell;
                addPanel(type);
            });
    connect(m_factory.get(), &PanelCellFactory::panelDragStarted, this,
            [this](QWidget * /*cell*/, const QString &type) {
                m_services.editor.dragNewPanel(this, type);
            });
    connect(m_factory.get(), &PanelCellFactory::editRequested, this,
            [this] { m_services.locks.setUnlocked(m_dashboard, true); });
    connect(m_factory.get(), &PanelCellFactory::maximizeRequested, this,
            [this](QWidget *cell) { toggleMaximized(cell); });

    connect(qApp, &QApplication::focusChanged, this,
            [this](QWidget * /*old*/, QWidget *now) { focusMovedTo(now); });
    m_factory->tellPanels();
}

DashboardPage::~DashboardPage()
{
    // The view goes before the factory that it uses. It still knows a maximized cell, which is this
    // page's by now, so that one goes after it.
    disconnect(qApp, nullptr, this, nullptr);
    delete m_view;
    delete m_maximized.data();
}

void DashboardPage::setFrameColor(const QColor &color)
{
    m_frameColor = color;
    m_view->setFrameColor(color);
    update();
}

void DashboardPage::paintEvent(QPaintEvent *event)
{
    if (m_frameColor.isValid())
        QPainter(this).fillRect(event->rect(), m_frameColor);
}

void DashboardPage::focusMovedTo(QWidget *widget)
{
    // Focus that leaves for a menu or another window leaves the cell marked: commands still act on
    // it.
    if (!widget || !isAncestorOf(widget))
        return;
    QWidget *cell = widget;
    while (cell && !qobject_cast<CellFrame *>(cell))
        cell = cell->parentWidget();
    if (!cell || cell == m_focused)
        return;
    m_focused = cell;
    showFocus();
}

// The mark tells one cell from the others, so a single cell has none.
void DashboardPage::showFocus()
{
    const bool several = layout::cellPaths(m_view->tree()).size() > 1;
    for (const NodePath &path : layout::cellPaths(m_view->tree())) {
        if (auto *frame = qobject_cast<CellFrame *>(m_view->cellAt(path)))
            frame->setCellFocused(several && frame == m_focused);
    }
}

void DashboardPage::addPanel(const QString &type)
{
    const std::vector<QWidget *> cells = m_view->visibleCells();
    const auto area = [](const QWidget *cell) { return qint64(cell->width()) * cell->height(); };
    const QWidget *target = nullptr;
    if (isEmptyCell(*m_view, m_focused))
        target = m_focused;
    if (!target) {
        const auto found = std::ranges::find_if(
            cells, [this](const QWidget *cell) { return isEmptyCell(*m_view, cell); });
        if (found != cells.end())
            target = *found;
    }
    DropZone zone; // the center
    if (!target && !cells.empty()) {
        target = *std::ranges::max_element(cells, {}, area);
        zone.kind = DropZone::Kind::Edge;
        zone.edge = target->width() >= target->height() ? Edge::Right : Edge::Bottom;
    }
    const std::optional<NodePath> path = target ? m_view->pathOf(target) : std::nullopt;
    if (path)
        m_services.editor.drop(m_dashboard, {*path, zone}, {type, std::nullopt});
}

CellFrame *DashboardPage::cellWith(const QString &session) const
{
    std::vector<QWidget *> cells = m_view->visibleCells();
    if (m_maximized)
        cells.insert(cells.begin(), m_maximized);
    for (const NodePath &path : layout::cellPaths(m_view->tree()))
        cells.push_back(m_view->cellAt(path));
    for (QWidget *cell : cells) {
        auto *frame = qobject_cast<CellFrame *>(cell);
        const auto *panel = frame ? qobject_cast<PanelWidget *>(frame->body()) : nullptr;
        if (panel && panel->hasSession(session))
            return frame;
    }
    return nullptr;
}

void DashboardPage::showSession(const QString &session)
{
    CellFrame *cell = cellWith(session);
    if (!cell)
        return;
    if (cell != m_maximized)
        restore();
    if (const auto path = m_view->pathOf(cell))
        m_view->bringToFront(*path);
    qobject_cast<PanelWidget *>(cell->body())->showSession(session);
}

QWidget *DashboardPage::cellToMaximize() const
{
    const std::vector<QWidget *> cells = m_view->visibleCells();
    QWidget *cell = m_focused;
    if (!cell || std::ranges::find(cells, cell) == cells.end())
        cell = cells.size() == 1 ? cells.front() : nullptr;
    return isEmptyCell(*m_view, cell) ? nullptr : cell;
}

bool DashboardPage::canMaximize() const
{
    return m_maximized || cellToMaximize();
}

bool DashboardPage::isCellMaximized(const QWidget *cell) const
{
    return cell ? cell == m_maximized : !m_maximized.isNull();
}

void DashboardPage::toggleMaximized(QWidget *cell)
{
    if (m_maximized) {
        restore();
        return;
    }
    if (!cell)
        cell = cellToMaximize();
    const std::optional<NodePath> path = cell ? m_view->pathOf(cell) : std::nullopt;
    if (!path)
        return;
    const bool hadFocus = cell->isAncestorOf(QApplication::focusWidget());
    m_view->detachCell(*path);
    m_view->hide();
    layout()->addWidget(cell);
    cell->show();
    m_maximized = cell;
    if (auto *frame = qobject_cast<CellFrame *>(cell))
        frame->setMaximized(true);
    if (hadFocus)
        cell->setFocus();
    emit maximizedChanged();
}

void DashboardPage::restore()
{
    QWidget *cell = m_maximized;
    if (!cell)
        return;
    m_maximized.clear();
    layout()->removeWidget(cell);
    if (auto *frame = qobject_cast<CellFrame *>(cell))
        frame->setMaximized(false);
    m_view->reattachCell(cell);
    cell->show();
    m_view->show();
    emit maximizedChanged();
}

} // namespace highraven
