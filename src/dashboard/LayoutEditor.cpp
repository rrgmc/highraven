// Copied from src/layout/LayoutEditor.cpp of mirante-core (https://github.com/rrgmc/mirante-core),
// and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dashboard/LayoutEditor.h"

#include "dashboard/DashboardStore.h"
#include "dashboard/layout/CellFrame.h"
#include "dashboard/layout/LayoutView.h"
#include "dashboard/panels/PanelRegistry.h"

#include <QDrag>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QTimer>

#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace highraven
{

namespace
{

using Kind = LayoutNode::Kind;

constexpr int dragPixmapWidth = 240;

NodePath childOf(NodePath path, int index)
{
    path.push_back(index);
    return path;
}

std::optional<NodePath> parentOf(const NodePath &path)
{
    if (path.empty())
        return std::nullopt;
    return NodePath(path.begin(), path.end() - 1);
}

// True if the node at path is a tab of a tab group.
bool isTab(const LayoutNode &tree, const NodePath &path)
{
    const std::optional<NodePath> parent = parentOf(path);
    const LayoutNode *node = parent ? layout::nodeAt(tree, *parent) : nullptr;
    return node && node->kind == Kind::Tabs;
}

bool hasPanels(const LayoutNode &node)
{
    bool any = false;
    layout::forEachPanel(node, [&any](const Panel &) { any = true; });
    return any;
}

QString panelIdAt(const LayoutNode &node)
{
    return node.panel ? node.panel->id : QString();
}

// A menu that goes when it closes. Its commands run once the menu has closed and the event handler
// that opened it has returned: they may rebuild the view, and with it the cell that asked.
class Menu
{
public:
    Menu(QWidget *parent, QObject *receiver) : m_menu(new QMenu(parent)), m_receiver(receiver)
    {
        m_menu->setAttribute(Qt::WA_DeleteOnClose);
        m_menu->setObjectName(QStringLiteral("layoutMenu"));
    }

    QAction *add(const QString &text, std::function<void()> command)
    {
        QAction *action = m_menu->addAction(text);
        QObject::connect(action, &QAction::triggered, m_receiver, std::move(command),
                         Qt::QueuedConnection);
        return action;
    }

    void fillFrom(PanelWidget *panel) { panel->fillCellMenu(m_menu); }

    void separator() { m_menu->addSeparator(); }

    void popup(const QPoint &globalPos)
    {
        if (m_menu->isEmpty())
            delete m_menu;
        else
            m_menu->popup(globalPos);
    }

private:
    QMenu *m_menu;
    QObject *m_receiver;
};

bool askToRemove(QWidget *parent, const QString &question)
{
    QMessageBox box(QMessageBox::Question, LayoutEditor::tr("Remove"), question,
                    QMessageBox::Cancel, parent);
    box.setTextFormat(Qt::PlainText);
    box.setObjectName(QStringLiteral("confirmRemove"));
    QPushButton *remove = box.addButton(LayoutEditor::tr("Remove"), QMessageBox::AcceptRole);
    box.setDefaultButton(remove);
    box.exec();
    return box.clickedButton() == static_cast<QAbstractButton *>(remove);
}

} // namespace

struct LayoutEditor::Private {
    struct Attached {
        QString dashboard;
        Page page;
    };

    LayoutEditor *q = nullptr;
    DashboardStore &store;
    const PanelRegistry &registry;
    QString countText;
    std::map<LayoutView *, Attached> views;
    std::function<bool(QWidget *, const QString &)> confirm = askToRemove;

    // A drop of something that this editor drags is applied after the drag ends, because the drag
    // runs inside the event handler of the dragged cell.
    int dragging = 0;
    std::optional<std::function<void()>> pendingDrop;

    Private(DashboardStore &s, const PanelRegistry &r, const QString &text)
        : store(s), registry(r), countText(text)
    {
    }

    QString titleFor(const LayoutNode &node) const;
    LayoutNode nameUntitledTabs(const LayoutNode &tree, const NodePath &path) const;
    std::optional<EditResult> insert(const LayoutNode &tree, const DropTarget &target,
                                     const Panel &panel, const QString &title) const;
    // The edits that a drop makes, or nothing when it is not possible. So the overlay can ask
    // whether a drop would work without making it.
    using Edits = std::vector<std::pair<QString, LayoutNode>>;
    std::optional<Edits> planDrop(const QString &dashboard, const DropTarget &target,
                                  const DragPayload &payload) const;

    void showCellMenu(LayoutView *view, const NodePath &path, const QPoint &globalPos);
    void addTitleBarCommand(Menu &menu, const QString &dashboard, const Panel &panel);
    void addLayoutCommands(Menu &menu, LayoutView *view, const QString &dashboard,
                           const LayoutNode &tree, const NodePath &path);
    void showTabMenu(LayoutView *view, const NodePath &tabsPath, int index,
                     const QPoint &globalPos);
    void startDrag(LayoutView *view, const NodePath &path);
    void runDrag(QWidget *source, const DragPayload &payload, const QPixmap &pixmap,
                 Qt::DropAction action);
    void onDropped(LayoutView *view, const DropTarget &target, const DragPayload &payload);
};

// The title of a tab made around a node: the panel's own title, or its type's name.
QString LayoutEditor::Private::titleFor(const LayoutNode &node) const
{
    if (node.kind != Kind::Cell)
        return LayoutEditor::tr("Tab");
    return node.panel ? q->tabTitle(*node.panel) : QString();
}

// Gives the untitled tabs of the tab group that holds the node at path a title, such as the tab of
// a node that addTab or moveNode wrapped in a new group, or an empty one that got its panel.
LayoutNode LayoutEditor::Private::nameUntitledTabs(const LayoutNode &tree,
                                                   const NodePath &path) const
{
    const std::optional<NodePath> tabsPath = parentOf(path);
    const LayoutNode *tabs = tabsPath ? layout::nodeAt(tree, *tabsPath) : nullptr;
    if (!tabs || tabs->kind != Kind::Tabs)
        return tree;
    LayoutNode result = tree;
    for (std::size_t i = 0; i < tabs->children.size(); ++i) {
        if (i >= tabs->titles.size() || tabs->titles[i].isEmpty())
            result = layout::renameTab(result, *tabsPath, int(i), titleFor(tabs->children[i]));
    }
    return result;
}

// Puts a new cell with the panel in the zone of the target node.
std::optional<EditResult> LayoutEditor::Private::insert(const LayoutNode &tree,
                                                        const DropTarget &target,
                                                        const Panel &panel,
                                                        const QString &title) const
{
    const LayoutNode *node = layout::nodeAt(tree, target.path);
    if (!node)
        return std::nullopt;

    switch (target.zone.kind) {
    case DropZone::Kind::Edge:
        return layout::splitCell(tree, target.path, target.zone.edge, panel);

    case DropZone::Kind::Center:
        if (node->kind == Kind::Cell && !node->panel)
            return EditResult{layout::setPanel(tree, target.path, panel), target.path};
        if (node->kind == Kind::Tabs)
            return layout::insertTab(tree, target.path, int(node->children.size()), panel, title);
        return layout::addTab(tree, target.path, panel, title);

    case DropZone::Kind::TabBar:
        if (node->kind != Kind::Tabs || target.zone.tabIndex < 0 ||
            target.zone.tabIndex > int(node->children.size()))
            return std::nullopt;
        return layout::insertTab(tree, target.path, target.zone.tabIndex, panel, title);

    case DropZone::Kind::Replace:
        if (node->kind != Kind::Cell)
            return std::nullopt;
        return EditResult{layout::setPanel(tree, target.path, panel), target.path};
    }
    return std::nullopt;
}

std::optional<LayoutEditor::Private::Edits>
LayoutEditor::Private::planDrop(const QString &dashboard, const DropTarget &target,
                                const DragPayload &payload) const
{
    const LayoutNode *tree = store.layout(dashboard);
    if (!tree)
        return std::nullopt;
    const auto named = [this](const EditResult &result) {
        return nameUntitledTabs(result.tree, result.path);
    };

    if (!payload.source) {
        if (!registry.contains(payload.newType))
            return std::nullopt;
        const PanelType &type = registry.type(payload.newType);
        const Panel panel{newId(), type.id(), QString(), type.defaultSettings(), {}};
        const std::optional<EditResult> result = insert(*tree, target, panel, q->tabTitle(panel));
        if (!result)
            return std::nullopt;
        return Edits{{dashboard, named(*result)}};
    }

    // The node must still be what was dragged.
    const DragSource &source = *payload.source;
    const LayoutNode *sourceTree = store.layout(source.dashboard);
    const LayoutNode *node = sourceTree ? layout::nodeAt(*sourceTree, source.path) : nullptr;
    if (!node || panelIdAt(*node) != source.panel)
        return std::nullopt;

    if (source.dashboard == dashboard) {
        const EditResult result = layout::moveNode(*tree, source.path, target.path, target.zone);
        // A failed move returns the root path; a done one never does.
        if (result.path.empty())
            return std::nullopt;
        return Edits{{dashboard, named(result)}};
    }

    // Only a panel moves to another dashboard: a tab group or a split stays in its own.
    if (node->kind != Kind::Cell || !node->panel)
        return std::nullopt;
    Panel panel = *node->panel;
    if (layout::findPanel(*tree, panel.id))
        panel.id = newId();
    QString title = q->tabTitle(panel);
    // It keeps the title of its tab, and whether that shows a count.
    bool isCounted = false;
    if (const std::optional<NodePath> parentPath = parentOf(source.path)) {
        const LayoutNode *parent = layout::nodeAt(*sourceTree, *parentPath);
        const auto index = std::size_t(source.path.back());
        if (parent->kind == Kind::Tabs && index < parent->titles.size() &&
            !parent->titles[index].isEmpty())
            title = parent->titles[index];
        isCounted = layout::isTabCounted(*parent, source.path.back());
    }
    std::optional<EditResult> result = insert(*tree, target, panel, title);
    if (!result)
        return std::nullopt;
    if (isCounted && isTab(result->tree, result->path))
        result->tree =
            layout::setTabCounted(result->tree, *parentOf(result->path), result->path.back(), true);
    return Edits{{source.dashboard, layout::removeNode(*sourceTree, source.path)},
                 {dashboard, named(*result)}};
}

void LayoutEditor::Private::showCellMenu(LayoutView *view, const NodePath &path,
                                         const QPoint &globalPos)
{
    const auto found = views.find(view);
    if (found == views.end())
        return;
    const QString dashboard = found->second.dashboard;
    const Page &page = found->second.page;
    const LayoutNode *tree = store.layout(dashboard);
    const LayoutNode *node = tree ? layout::nodeAt(*tree, path) : nullptr;
    if (!node)
        return;

    Menu menu(view, q);
    if (node->panel) {
        // What does not edit the layout is offered on a locked dashboard too.
        const QPointer<QWidget> cell = view->cellAt(path);
        const auto *frame = qobject_cast<CellFrame *>(cell.data());
        if (const QPointer<PanelWidget> widget =
                frame ? qobject_cast<PanelWidget *>(frame->body()) : nullptr) {
            menu.add(LayoutEditor::tr("Edit Panel..."),
                     [widget] {
                         if (widget)
                             widget->edit();
                     })
                ->setObjectName(QStringLiteral("editPanel"));
            if (!page.hidesTitleBars || !page.hidesTitleBars())
                addTitleBarCommand(menu, dashboard, *node->panel);
            menu.fillFrom(widget);
        }
        if (page.toggleMaximized) {
            menu.add(page.isMaximized(cell) ? LayoutEditor::tr("Restore")
                                            : LayoutEditor::tr("Maximize"),
                     [toggle = page.toggleMaximized, cell] {
                         if (cell)
                             toggle(cell);
                     });
        }
    }
    if (view->editMode())
        addLayoutCommands(menu, view, dashboard, *tree, path);
    menu.popup(globalPos);
}

void LayoutEditor::Private::addTitleBarCommand(Menu &menu, const QString &dashboard,
                                               const Panel &panel)
{
    menu.add(panel.hidesHeader ? LayoutEditor::tr("Show Title Bar")
                               : LayoutEditor::tr("Hide Title Bar"),
             [this, dashboard, id = panel.id, hidesHeader = !panel.hidesHeader] {
                 const LayoutNode *tree = store.layout(dashboard);
                 const Panel *stored = tree ? layout::findPanel(*tree, id) : nullptr;
                 if (!stored)
                     return;
                 Panel changed = *stored;
                 changed.hidesHeader = hidesHeader;
                 store.setPanel(dashboard, changed);
             })
        ->setObjectName(QStringLiteral("hidesHeader"));
}

void LayoutEditor::Private::addLayoutCommands(Menu &menu, LayoutView *view,
                                              const QString &dashboard, const LayoutNode &tree,
                                              const NodePath &path)
{
    const LayoutNode &node = *layout::nodeAt(tree, path);
    const QPointer<LayoutView> guard(view);
    // The question is for a command that removes a panel.
    const auto command = [&](const QString &text, CellCommand cellCommand,
                             const QString &question = {}) {
        menu.add(text, [this, guard, dashboard, path, cellCommand, question] {
            if (question.isEmpty() || (guard && confirm(guard, question)))
                q->cellCommand(dashboard, path, cellCommand);
        });
    };
    menu.separator();
    command(LayoutEditor::tr("Split Right"), CellCommand::SplitRight);
    command(LayoutEditor::tr("Split Down"), CellCommand::SplitDown);
    // A cell that is already a tab gets more tabs with "Add Tab". Wrapping it again would only nest
    // another tab bar.
    if (!isTab(tree, path))
        command(LayoutEditor::tr("Wrap in Tabs"), CellCommand::WrapInTabs);
    command(LayoutEditor::tr("Add Tab"), CellCommand::AddTab);
    if (node.panel)
        command(LayoutEditor::tr("Duplicate Panel"), CellCommand::Duplicate);
    menu.separator();
    if (node.panel) {
        command(LayoutEditor::tr("Clear Cell..."), CellCommand::ClearCell,
                LayoutEditor::tr("Remove this panel and its settings? The cell stays, empty."));
    }
    if (path.empty())
        return;
    if (node.panel) {
        command(LayoutEditor::tr("Remove Cell..."), CellCommand::RemoveCell,
                LayoutEditor::tr("Remove this cell, with its panel and the panel's settings?"));
    } else {
        command(LayoutEditor::tr("Remove Cell"), CellCommand::RemoveCell);
    }
}

void LayoutEditor::Private::showTabMenu(LayoutView *view, const NodePath &tabsPath, int index,
                                        const QPoint &globalPos)
{
    const auto found = views.find(view);
    if (found == views.end() || index < 0)
        return;
    const QString dashboard = found->second.dashboard;
    const LayoutNode *tree = store.layout(dashboard);
    const LayoutNode *tabs = tree ? layout::nodeAt(*tree, tabsPath) : nullptr;
    if (!tabs || tabs->kind != Kind::Tabs || index >= int(tabs->children.size()))
        return;
    const QString title =
        std::size_t(index) < tabs->titles.size() ? tabs->titles[std::size_t(index)] : QString();

    Menu menu(view, q);
    // What does not edit the layout is offered on a locked dashboard too.
    const auto addCount = [&] {
        const bool isCounted = layout::isTabCounted(*tabs, index);
        QAction *count = menu.add(countText, [this, dashboard, tabsPath, index, isCounted] {
            q->setTabCounted(dashboard, tabsPath, index, !isCounted);
        });
        count->setCheckable(true);
        count->setChecked(isCounted);
    };
    if (!view->editMode()) {
        addCount();
        menu.popup(globalPos);
        return;
    }
    const QPointer<LayoutView> guard(view);
    const auto command = [&](const QString &text, TabCommand tabCommand,
                             const QString &question = {}) {
        return menu.add(text, [this, guard, dashboard, tabsPath, index, tabCommand, question] {
            if (question.isEmpty() || (guard && confirm(guard, question)))
                q->tabCommand(dashboard, tabsPath, index, tabCommand);
        });
    };
    command(LayoutEditor::tr("Add Tab"), TabCommand::AddTab);
    menu.add(LayoutEditor::tr("Rename Tab..."), [this, guard, dashboard, tabsPath, index, title] {
        bool ok = false;
        const QString renamed =
            QInputDialog::getText(guard, LayoutEditor::tr("Rename tab"), LayoutEditor::tr("Title:"),
                                  QLineEdit::Normal, title, &ok)
                .trimmed();
        if (ok && !renamed.isEmpty())
            q->renameTab(dashboard, tabsPath, index, renamed);
    });
    addCount();
    menu.separator();
    command(LayoutEditor::tr("Move Left"), TabCommand::MoveLeft)->setEnabled(index > 0);
    command(LayoutEditor::tr("Move Right"), TabCommand::MoveRight)
        ->setEnabled(index + 1 < int(tabs->children.size()));
    // Only a group of one tab can be ungrouped: its tab's content takes its place.
    if (tabs->children.size() == 1)
        command(LayoutEditor::tr("Ungroup"), TabCommand::Ungroup);
    menu.separator();
    if (hasPanels(tabs->children[std::size_t(index)])) {
        command(LayoutEditor::tr("Delete Tab..."), TabCommand::Delete,
                LayoutEditor::tr("Delete the tab \"%1\", with its panels and their settings?")
                    .arg(title));
    } else {
        command(LayoutEditor::tr("Delete Tab"), TabCommand::Delete);
    }
    menu.popup(globalPos);
}

void LayoutEditor::Private::startDrag(LayoutView *view, const NodePath &path)
{
    const auto found = views.find(view);
    const LayoutNode *node = layout::nodeAt(view->tree(), path);
    if (found == views.end() || !node)
        return;
    QPixmap pixmap;
    if (QWidget *widget = view->widgetAt(path); widget && widget->width() > 0) {
        pixmap = widget->grab();
        if (pixmap.deviceIndependentSize().width() > dragPixmapWidth)
            pixmap = pixmap.scaledToWidth(int(dragPixmapWidth * pixmap.devicePixelRatio()),
                                          Qt::SmoothTransformation);
    }
    runDrag(view, {QString(), DragSource{found->second.dashboard, path, panelIdAt(*node)}}, pixmap,
            Qt::MoveAction);
}

void LayoutEditor::Private::runDrag(QWidget *source, const DragPayload &payload,
                                    const QPixmap &pixmap, Qt::DropAction action)
{
    auto *drag = new QDrag(source);
    drag->setMimeData(dragMimeData(payload).release());
    if (!pixmap.isNull()) {
        drag->setPixmap(pixmap);
        drag->setHotSpot(QPoint(int(pixmap.deviceIndependentSize().width() / 2), 10));
    }
    ++dragging;
    drag->exec(action); // Qt deletes the drag
    --dragging;
    if (dragging == 0 && pendingDrop) {
        const std::function<void()> apply = std::move(*pendingDrop);
        pendingDrop.reset();
        QTimer::singleShot(0, q, apply);
    }
}

void LayoutEditor::Private::onDropped(LayoutView *view, const DropTarget &target,
                                      const DragPayload &payload)
{
    const auto found = views.find(view);
    if (found == views.end())
        return;
    std::function<void()> apply = [this, dashboard = found->second.dashboard, target, payload] {
        q->drop(dashboard, target, payload);
    };
    if (dragging > 0)
        pendingDrop = std::move(apply);
    else
        QTimer::singleShot(0, q, apply);
}

LayoutEditor::LayoutEditor(DashboardStore &store, const PanelRegistry &registry,
                           const QString &countText, QObject *parent)
    : QObject(parent), d(std::make_unique<Private>(store, registry, countText))
{
    d->q = this;
}

LayoutEditor::~LayoutEditor()
{
    // The connections read d, so they go before it.
    for (const auto &[view, attached] : d->views) {
        disconnect(view, nullptr, this, nullptr);
        delete view->findChild<DropOverlay *>(Qt::FindDirectChildrenOnly);
    }
}

void LayoutEditor::attach(LayoutView *view, const QString &dashboard, Page page)
{
    Q_ASSERT(!d->views.contains(view));
    d->views[view] = {dashboard, std::move(page)};

    connect(view, &QObject::destroyed, this, [this, view] { d->views.erase(view); });
    connect(view, &LayoutView::cellMenuRequested, this,
            [this, view](const NodePath &path, const QPoint &globalPos) {
                d->showCellMenu(view, path, globalPos);
            });
    connect(view, &LayoutView::tabMenuRequested, this,
            [this, view](const NodePath &tabsPath, int index, const QPoint &globalPos) {
                d->showTabMenu(view, tabsPath, index, globalPos);
            });
    connect(view, &LayoutView::cellDragStarted, this,
            [this, view](const NodePath &path) { d->startDrag(view, path); });
    connect(view, &LayoutView::tabAddRequested, this, [this, dashboard](const NodePath &tabsPath) {
        const LayoutNode *tree = d->store.layout(dashboard);
        const LayoutNode *tabs = tree ? layout::nodeAt(*tree, tabsPath) : nullptr;
        if (tabs && tabs->kind == Kind::Tabs && !tabs->children.empty())
            tabCommand(dashboard, tabsPath, int(tabs->children.size()) - 1, TabCommand::AddTab);
    });
    connect(view, &LayoutView::treeEdited, this,
            [this, dashboard](const LayoutNode &tree) { d->store.setLayout(dashboard, tree); });

    auto *overlay = new DropOverlay(view);
    overlay->setAcceptor([this, dashboard](const DropTarget &target, const DragPayload &payload) {
        return d->planDrop(dashboard, target, payload).has_value();
    });
    connect(overlay, &DropOverlay::dropped, this,
            [this, view](const DropTarget &target, const DragPayload &payload) {
                d->onDropped(view, target, payload);
            });
}

void LayoutEditor::cellCommand(const QString &dashboard, const NodePath &path, CellCommand command)
{
    const LayoutNode *tree = d->store.layout(dashboard);
    const LayoutNode *node = tree ? layout::nodeAt(*tree, path) : nullptr;
    if (!node)
        return;

    LayoutNode edited;
    switch (command) {
    case CellCommand::SplitRight:
        edited = layout::splitCell(*tree, path, Edge::Right, std::nullopt).tree;
        break;
    case CellCommand::SplitDown:
        edited = layout::splitCell(*tree, path, Edge::Bottom, std::nullopt).tree;
        break;
    case CellCommand::WrapInTabs:
        if (isTab(*tree, path))
            return;
        edited = layout::wrapInTabs(*tree, path, d->titleFor(*node)).tree;
        break;
    case CellCommand::AddTab: {
        const EditResult result = layout::addTab(*tree, path, std::nullopt, QString());
        edited = d->nameUntitledTabs(result.tree, result.path);
        break;
    }
    case CellCommand::Duplicate: {
        if (!node->panel)
            return;
        Panel copy = *node->panel;
        copy.id = newId();
        if (isTab(*tree, path))
            edited =
                layout::insertTab(*tree, *parentOf(path), path.back() + 1, copy, tabTitle(copy))
                    .tree;
        else
            edited = layout::splitCell(*tree, path, Edge::Right, copy).tree;
        break;
    }
    case CellCommand::ClearCell:
        edited = layout::setPanel(*tree, path, std::nullopt);
        break;
    case CellCommand::RemoveCell:
        edited = layout::removeNode(*tree, path);
        break;
    }
    d->store.setLayout(dashboard, edited);
}

void LayoutEditor::tabCommand(const QString &dashboard, const NodePath &tabsPath, int index,
                              TabCommand command)
{
    const LayoutNode *tree = d->store.layout(dashboard);
    const LayoutNode *tabs = tree ? layout::nodeAt(*tree, tabsPath) : nullptr;
    if (!tabs || tabs->kind != Kind::Tabs || index < 0 || index >= int(tabs->children.size()))
        return;

    LayoutNode edited;
    switch (command) {
    case TabCommand::AddTab:
        edited = layout::insertTab(*tree, tabsPath, index + 1, std::nullopt, QString()).tree;
        break;
    case TabCommand::Delete:
        edited = layout::removeNode(*tree, childOf(tabsPath, index));
        break;
    case TabCommand::MoveLeft:
        if (index == 0)
            return;
        edited = layout::moveTab(*tree, tabsPath, index, index - 1);
        break;
    case TabCommand::MoveRight:
        if (index + 1 >= int(tabs->children.size()))
            return;
        edited = layout::moveTab(*tree, tabsPath, index, index + 1);
        break;
    case TabCommand::Ungroup:
        // Normalization replaces a collapsing group of one tab by its content.
        if (tabs->children.size() != 1)
            return;
        edited = layout::setCollapseSingle(*tree, tabsPath, true);
        break;
    }
    d->store.setLayout(dashboard, edited);
}

void LayoutEditor::renameTab(const QString &dashboard, const NodePath &tabsPath, int index,
                             const QString &title)
{
    if (const LayoutNode *tree = d->store.layout(dashboard))
        d->store.setLayout(dashboard, layout::renameTab(*tree, tabsPath, index, title));
}

void LayoutEditor::setTabCounted(const QString &dashboard, const NodePath &tabsPath, int index,
                                 bool isCounted)
{
    if (const LayoutNode *tree = d->store.layout(dashboard))
        d->store.setLayout(dashboard, layout::setTabCounted(*tree, tabsPath, index, isCounted));
}

bool LayoutEditor::drop(const QString &dashboard, const DropTarget &target,
                        const DragPayload &payload)
{
    const std::optional<Private::Edits> edits = d->planDrop(dashboard, target, payload);
    if (!edits)
        return false;
    d->store.setLayouts(*edits);
    return true;
}

void LayoutEditor::dragNewPanel(QWidget *source, const QString &type)
{
    if (!d->registry.contains(type))
        return;
    const PanelType &panelType = d->registry.type(type);

    // A small card with the type's icon and name.
    const QFontMetrics metrics(source->font());
    const int icon = metrics.height();
    const QSize size(metrics.horizontalAdvance(panelType.name()) + icon + 30, icon + 14);
    QPixmap pixmap(size * source->devicePixelRatioF());
    pixmap.setDevicePixelRatio(source->devicePixelRatioF());
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setFont(source->font());
    painter.setPen(source->palette().color(QPalette::Highlight));
    painter.setBrush(source->palette().color(QPalette::Window));
    painter.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1, size.height() - 1), 6, 6);
    panelType.icon().paint(&painter, QRect(10, 7, icon, icon));
    painter.setPen(source->palette().color(QPalette::WindowText));
    painter.drawText(QRect(16 + icon, 0, size.width() - icon - 16, size.height()),
                     Qt::AlignVCenter | Qt::AlignLeft, panelType.name());
    painter.end();

    d->runDrag(source, {type, std::nullopt}, pixmap, Qt::CopyAction);
}

QString LayoutEditor::tabTitle(const Panel &panel) const
{
    return panel.title.isEmpty() ? d->registry.type(panel.type).name() : panel.title;
}

void LayoutEditor::setConfirm(std::function<bool(QWidget *parent, const QString &question)> confirm)
{
    d->confirm = std::move(confirm);
}

} // namespace highraven
