#include "ui/dashboard/PanelCellFactory.h"

#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/PanelTypeList.h"
#include "ui/data/CollectorData.h"
#include "ui/layout/CellFrame.h"
#include "ui/panels/PanelRegistry.h"
#include "ui/style/Icons.h"
#include "ui/style/MessageView.h"

#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <utility>

namespace highraven
{

PanelCellFactory::PanelCellFactory(DashboardStore &store, const PanelRegistry &registry,
                                   const CollectorData *data, const QString &dashboard,
                                   QObject *parent)
    : QObject(parent), m_store(store), m_registry(registry), m_data(data), m_dashboard(dashboard)
{
}

QWidget *PanelCellFactory::createCell(const std::optional<Panel> &panel, QWidget *parent)
{
    auto *frame = new CellFrame(parent);
    if (!panel) {
        fillEmptyCell(frame);
        return frame;
    }

    const PanelType &type = m_registry.type(panel->type);
    frame->setType(type.id(), type.name(), type.icon(), m_registry.contains(panel->type));
    PanelWidget *widget = type.createWidget(frame);
    widget->setSettings(panel->settings);
    setFilters(widget);
    m_widgets.insert(panel->id, widget);
    frame->setBody(widget);
    frame->setHeaderWidget(widget->headerWidget());
    frame->setCounts(widget->counts());
    frame->setItemCount(widget->itemCount());
    frame->setMaximizeButtonVisible(true);
    showLook(frame, widget, *panel);

    connect(widget, &PanelWidget::settingsChanged, this, [this, widget, id = panel->id] {
        const LayoutNode *tree = m_store.layout(m_dashboard);
        const Panel *stored = tree ? layout::findPanel(*tree, id) : nullptr;
        if (!stored)
            return;
        Panel changed = *stored;
        changed.settings = widget->settings();
        m_store.setPanel(m_dashboard, changed);
    });
    connect(widget, &PanelWidget::lookChanged, this, [this, id = panel->id](const PanelLook &look) {
        const LayoutNode *tree = m_store.layout(m_dashboard);
        const Panel *stored = tree ? layout::findPanel(*tree, id) : nullptr;
        if (!stored)
            return;
        Panel changed = *stored;
        changed.title = look.title;
        changed.color = look.color;
        changed.hidesHeader = look.hidesHeader;
        changed.background = look.background;
        m_store.setPanel(m_dashboard, changed);
    });
    connect(&m_store, &DashboardStore::filterChanged, widget, [this, widget](const QString &id) {
        if (id == m_dashboard)
            setFilters(widget);
    });
    if (m_data) {
        connect(m_data, &CollectorData::quickFilterChanged, widget,
                [this, widget] { setFilters(widget); });
        const auto showAgain = [this, frame, widget] {
            showHeader(frame, widget->look() && widget->look()->hidesHeader);
        };
        connect(m_data, &CollectorData::hidesTitleBarsChanged, widget, showAgain);
        connect(m_data, &CollectorData::showsHiddenTitleBarsChanged, widget, showAgain);
    }
    connect(widget, &PanelWidget::countsChanged, frame, [frame, widget] {
        frame->setCounts(widget->counts());
        frame->setItemCount(widget->itemCount());
    });
    connect(frame, &CellFrame::itemCountWantedChanged, widget, &PanelWidget::setItemCountWanted);
    connect(frame, &CellFrame::maximizeRequested, this,
            [this, frame] { emit maximizeRequested(frame); });
    return frame;
}

void PanelCellFactory::updateCell(QWidget *cell, const Panel &panel)
{
    auto *frame = qobject_cast<CellFrame *>(cell);
    auto *widget = frame ? qobject_cast<PanelWidget *>(frame->body()) : nullptr;
    if (!widget)
        return;
    if (widget->settings() != panel.settings)
        widget->setSettings(panel.settings);
    showLook(frame, widget, panel);
}

void PanelCellFactory::tellPanels()
{
    m_widgets.removeIf([](const auto &entry) { return !entry.value(); });
    const LayoutNode *tree = m_store.layout(m_dashboard);
    if (!tree)
        return;
    QList<DashboardPanel> panels;
    layout::forEachPanel(*tree, [&](const Panel &panel) {
        if (PanelWidget *widget = m_widgets.value(panel.id))
            panels.append({panel.id,
                           panel.title.isEmpty() ? m_registry.type(panel.type).name() : panel.title,
                           widget});
    });
    for (const DashboardPanel &panel : std::as_const(panels))
        panel.widget->setDashboardPanels(panels);
}

void PanelCellFactory::setFilters(PanelWidget *widget) const
{
    const Dashboard *dashboard = m_store.find(m_dashboard);
    widget->setOuterFilters(dashboard ? dashboard->filter : QJsonObject(),
                            m_data ? m_data->quickFilter().toJson() : QJsonObject());
}

// The header has the title in place of the type, when there is one.
void PanelCellFactory::showLook(CellFrame *frame, PanelWidget *widget, const Panel &panel) const
{
    frame->setColor(QColor(panel.color));
    frame->setBackground(panel.background);
    frame->setTitle(panel.title, true);
    showHeader(frame, panel.hidesHeader);
    widget->setLook({panel.title, panel.color, panel.hidesHeader, panel.background});
}

void PanelCellFactory::showHeader(CellFrame *frame, bool isHidden) const
{
    frame->setHeaderShownInEditMode(!m_data || m_data->showsHiddenTitleBars());
    frame->setHeaderHidden(isHidden || (m_data && m_data->hidesTitleBars()));
}

// While editing, the list of panel types. While locked, only a way to start editing.
void PanelCellFactory::fillEmptyCell(CellFrame *frame)
{
    frame->setTitle(tr("Empty"));

    auto *body = new QStackedWidget;
    auto *locked = new MessageView(icons::icon(icons::Icon::AddPanel), tr("Nothing here yet"),
                                   tr("Edit the layout to add a panel."));
    auto *edit = new QPushButton(tr("Edit Layout"));
    edit->setObjectName(QStringLiteral("editLayoutButton"));
    connect(edit, &QPushButton::clicked, this, &PanelCellFactory::editRequested,
            Qt::QueuedConnection);
    locked->addWidget(edit);
    body->addWidget(locked);

    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page = new QWidget;
    page->setBackgroundRole(QPalette::Base);
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(8, 8, 8, 8);
    auto *heading = new QLabel(tr("Add a panel: click one, or drag it to its place."));
    heading->setWordWrap(true);
    column->addWidget(heading);
    auto *list = new PanelTypeList(m_registry);
    column->addWidget(list);
    column->addStretch(1);
    scroll->setWidget(page);
    body->addWidget(scroll);

    // Queued: the pick replaces this cell.
    connect(
        list, &PanelTypeList::picked, this,
        [this, frame](const QString &type) { emit panelPicked(frame, type); },
        Qt::QueuedConnection);
    connect(list, &PanelTypeList::dragStarted, this,
            [this, frame](const QString &type) { emit panelDragStarted(frame, type); });

    frame->setBody(body);
    const auto showPage = [frame, body](bool editing) {
        body->setCurrentIndex(editing ? 1 : 0);
        frame->setMenuButtonVisible(editing);
    };
    showPage(frame->editMode());
    connect(frame, &CellFrame::editModeChanged, body, showPage);
}

} // namespace highraven
