#include "ui/panels/SessionListPanel.h"

#include "ui/data/Texts.h"
#include "ui/panels/SessionDetailsPanel.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionColumnView.h"
#include "ui/rows/SessionColumns.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/sessions/FilterAround.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/sessions/SessionWindows.h"

#include <QActionGroup>
#include <QGuiApplication>
#include <QMenu>
#include <QStackedWidget>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionListPanel::SessionListPanel(const PanelServices &services, QWidget *parent)
    : DataPanel(services, parent), m_model(new SessionListModel(services.data, this))
{
    m_model->setActive(false); // until it is shown
    m_view = new RowListView(m_model, new SessionDelegate(*m_model, services.data, this), this);
    m_view->setObjectName(u"sessionList"_s);
    m_view->setAccessibleName(tr("Sessions"));
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    // Onto the group of another category. The model says where a session can go. updateDragging()
    // says whether one can be dragged at all.
    m_view->setDragDropMode(QAbstractItemView::DragDrop);
    m_view->setDefaultDropAction(Qt::MoveAction);
    m_view->setDragDropOverwriteMode(true); // onto a row, not between two
    m_columns = new SessionColumns(*m_model, *m_view->selectionModel(), services.data, this);
    m_columns->setObjectName(u"sessionColumns"_s);
    m_lists = new QStackedWidget(this);
    m_lists->addWidget(m_view);
    m_lists->addWidget(m_columns);
    setList(m_lists);
    setFocusProxy(m_view);

    listenTo(m_view);
    connect(m_columns, &SessionColumns::columnMade, this, [this](SessionColumnView *view) {
        view->setSelectionMode(m_view->selectionMode());
        view->setContextMenuPolicy(m_view->contextMenuPolicy());
        view->setDragDropMode(m_view->dragDropMode());
        view->setDefaultDropAction(m_view->defaultDropAction());
        view->setDragDropOverwriteMode(m_view->dragDropOverwriteMode());
        listenTo(view);
    });
    connect(m_columns, &SessionColumns::tabChosen, this, &SessionListPanel::settingsChanged);
    connect(m_columns, &SessionColumns::tabMenuWanted, this,
            [this](const QModelIndex &heading, const QPoint &position) {
                QMenu menu(this);
                fillMenu(&menu, heading);
                menu.exec(position);
            });
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &SessionListPanel::takeSelection);
    // When the model starts again, a selected row that is gone tells nothing.
    connect(m_model, &RowModel::aboutToUpdate, this, [this] { m_areRowsChanging = true; });
    connect(m_model, &RowModel::updated, this, [this] {
        takeSelection();
        m_areRowsChanging = false;
    });
    connect(m_model, &SessionListModel::countsChanged, this, &mirante::PanelWidget::countsChanged);
    connect(m_model, &RowModel::updated, this, &SessionListPanel::updateState);
    // The ages go on in the rows that are in sight, and stand still without a collector.
    connect(&services.data, &CollectorData::clockTicked, m_view, &RowListView::showTimeAgain);
    connect(&services.data, &CollectorData::clockTicked, m_columns, &SessionColumns::showTimeAgain);
    // Wider pills can move the progress of a row to a line of its own.
    connect(&services.data, &CollectorData::looksChanged, m_view, &RowListView::showTimeAgain);
    connect(&services.data, &CollectorData::looksChanged, m_columns,
            &SessionColumns::showTimeAgain);
    connect(m_model, &SessionListModel::lookChanged, m_view, &RowListView::placeAgain);
    for (const auto change : {&CollectorData::stateChanged, &CollectorData::looksChanged,
                              &CollectorData::attentionChanged, &CollectorData::groupColorsChanged,
                              &CollectorData::noticesChanged})
        connect(&services.data, change, this, &SessionListPanel::repaintRows);
    // One row can make the columns of all wider.
    connect(m_model, &RowModel::updated, this, &SessionListPanel::repaintRows);
    connect(&services.data, &CollectorData::flashWanted, this,
            [this](const QStringList &sessions, const QString &color) {
                flash(sessions, QColor(color));
            });
}

void SessionListPanel::listenTo(RowListView *view)
{
    connect(view, &QListView::clicked, this, [this](const QModelIndex &index) {
        // Not while several are being chosen.
        if (QGuiApplication::keyboardModifiers() == Qt::NoModifier)
            toggle(SessionColumns::inWhole(index));
        emit selectedSessionPicked();
        tellSelectedByUser();
    });
    connect(view, &RowListView::rowOpened, this,
            [this](const QModelIndex &index) { open(SessionColumns::inWhole(index)); });
    connect(view, &RowListView::middleClicked, this,
            [this](const QModelIndex &index, Qt::KeyboardModifiers modifiers) {
                if (const SessionRow *row = m_model->at(SessionColumns::inWhole(index));
                    row && row->session)
                    SessionCommands::openAtMiddleClick(collector(), row->session->session.id,
                                                       modifiers);
            });
    connect(view, &RowListView::returnPressed, this, [this](const QModelIndex &index) {
        const QModelIndex whole = SessionColumns::inWhole(index);
        const SessionRow *row = m_model->at(whole);
        if (row && row->isGroup)
            toggle(whole);
        else
            open(whole);
    });
    connect(view, &RowListView::expandRequested, this,
            [this](const QModelIndex &index, bool isExpanded) {
                const QModelIndex whole = SessionColumns::inWhole(index);
                const SessionRow *row = m_model->at(whole);
                if (row && row->isGroup && row->isCollapsed == isExpanded)
                    toggle(whole);
            });
    connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint &position) {
        QMenu menu(this);
        fillMenu(&menu, SessionColumns::inWhole(view->indexAt(position)));
        menu.exec(view->viewport()->mapToGlobal(position));
    });
}

void SessionListPanel::repaintRows()
{
    m_view->viewport()->update();
    m_columns->repaintAll();
}

void SessionListPanel::flash(const QStringList &sessions, const QColor &color)
{
    if (!isVisible())
        return;
    QStringList keys;
    for (const QString &session : sessions) {
        if (const QString key = m_model->keyShowing(session); !key.isEmpty())
            keys << key;
    }
    m_view->flash(keys, color);
    for (SessionColumnView *view : m_columns->columns())
        view->flash(keys, color);
}

void SessionListPanel::placeGroups()
{
    const GroupView view = m_model->settings().shownView();
    if (view == m_columns->shown())
        return;
    const bool areColumns = view != GroupView::List;
    const bool hadFocus = m_lists->currentWidget()->hasFocus();
    m_columns->setShown(view);
    m_lists->setCurrentWidget(areColumns ? static_cast<QWidget *>(m_columns) : m_view);
    setFocusProxy(m_lists->currentWidget());
    if (hadFocus)
        focusList();
    const QModelIndex current = m_view->currentIndex();
    if (areColumns)
        m_columns->reveal(current);
    else
        m_view->scrollTo(current);
}

void SessionListPanel::focusList()
{
    m_lists->currentWidget()->setFocus();
}

void SessionListPanel::setSettings(const QJsonObject &settings)
{
    m_model->setSettings(SessionListSettings::fromJson(settings));
    placeGroups();
    repaintRows(); // the colors are in no row
    takeFilter();
    updateDragging();
}

void SessionListPanel::setDashboardPanels(const QList<mirante::DashboardPanel> &panels)
{
    DataPanel::setDashboardPanels(panels);
    m_hasDetailsPanel = std::ranges::any_of(panels, [](const mirante::DashboardPanel &panel) {
        return qobject_cast<SessionDetailsPanel *>(panel.widget) != nullptr;
    });
    updateDragging();
}

void SessionListPanel::updateDragging()
{
    const bool canDrag = m_hasDetailsPanel || m_model->hasCategoryGroups();
    m_view->setDragEnabled(canDrag); // a new column takes it from there
    for (SessionColumnView *view : m_columns->columns())
        view->setDragEnabled(canDrag);
}

QString SessionListPanel::counts() const
{
    return texts::counts(m_model->sessionCount(), m_model->needsInputCount());
}

void SessionListPanel::edit()
{
    PanelSettingsDialog dialog(collector(), m_model->settings(), window(), look(), filterAround());
    if (dialog.exec() == QDialog::Accepted)
        take(dialog, dialog.settings().toJson());
}

void SessionListPanel::fillCellMenu(QMenu *menu)
{
    const SessionLayoutSet &set = collector().layouts().set();
    const QString chosen = m_model->settings().layout;
    QMenu *all = menu->addMenu(tr("Session Layout"));
    all->setObjectName(u"layouts"_s);
    auto *group = new QActionGroup(all);
    const auto add = [&](const QString &name, const QString &id, bool isChosen) {
        QAction *action = all->addAction(QString(name).replace(u'&', "&&"_L1), this,
                                         [this, id] { chooseLayout(id); });
        action->setCheckable(true);
        action->setChecked(isChosen);
        action->setData(id);
        group->addAction(action);
    };
    add(tr("Default (%1)").arg(set.standard().name), {}, !set.find(chosen));
    for (const SessionLayout &layout : set.layouts())
        add(layout.name, layout.id, layout.id == chosen);
    all->addSeparator();
    QAction *edit = all->addAction(tr("Edit Layouts..."));
    edit->setObjectName(u"editLayouts"_s);
    connect(
        edit, &QAction::triggered, this,
        [this] {
            SessionLayouts &layouts = collector().layouts();
            const QString used = layouts.set().used(m_model->settings().layout).id;
            if (const QString made =
                    SessionLayoutsDialog::edit(layouts, collector().looks(), used, window());
                !made.isEmpty())
                chooseLayout(made);
        },
        Qt::QueuedConnection);
}

void SessionListPanel::chooseLayout(const QString &id)
{
    SessionListSettings settings = m_model->settings();
    settings.layout = id;
    m_model->setSettings(settings);
    emit settingsChanged();
}

PanelFilter SessionListPanel::ownFilter() const
{
    const SessionListSettings &settings = m_model->settings();
    return {settings.filter, settings.usesDashboardFilter, settings.archived,
            settings.onlyArchived};
}

void SessionListPanel::applyFilter()
{
    m_model->setTakenFilter(takenFilter());
    m_model->setOuterFilter(outerFilter());
}

void SessionListPanel::collapse(const QString &path, bool isCollapsed)
{
    m_model->setCollapsed(path, isCollapsed);
    emit settingsChanged();
}

void SessionListPanel::pin(const QString &path, bool isPinned)
{
    m_model->setPinned(path, isPinned);
    emit settingsChanged();
}

void SessionListPanel::toggle(const QModelIndex &index)
{
    const SessionRow *row = m_model->at(index);
    if (!row || !row->isGroup)
        return;
    const QString path = row->path; // the row goes meanwhile
    collapse(path, !row->isCollapsed);
}

void SessionListPanel::showItem(const QString &session)
{
    const QString tab = m_model->settings().groupTab;
    if (m_model->expandTo(session))
        emit settingsChanged();
    const QModelIndex index = m_model->index(m_model->rowOf(session), 0);
    if (!index.isValid())
        return;
    m_view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    if (m_columns->isOn())
        m_columns->reveal(index);
    else
        m_view->scrollTo(index);
    if (m_model->settings().groupTab != tab)
        emit settingsChanged();
    focusList();
    emit selectedSessionPicked();
    tellSelectedByUser();
}

void SessionListPanel::open(const QModelIndex &index)
{
    if (const SessionRow *row = m_model->at(index); row && row->session)
        services().windows.open(row->session->session.id);
}

QList<SessionPointer> SessionListPanel::selected() const
{
    QModelIndexList indexes = m_view->selectionModel()->selectedIndexes();
    std::ranges::sort(indexes, {}, &QModelIndex::row);
    QList<SessionPointer> sessions;
    for (const QModelIndex &index : std::as_const(indexes)) {
        if (const SessionRow *row = m_model->at(index); row && row->session)
            sessions << row->session;
    }
    return sessions;
}

void SessionListPanel::takeSelection()
{
    const QList<SessionPointer> sessions = selected();
    if (sessions.size() > 1)
        return;
    const QString session = sessions.isEmpty() ? QString() : sessions.first()->session.id;
    if (session == m_selectedSession)
        return;
    m_selectedSession = session;
    emit selectedSessionChanged();
    if (!m_areRowsChanging)
        tellSelectedByUser();
}

void SessionListPanel::tellSelectedByUser()
{
    if (!m_selectedSession.isEmpty() && selected().size() == 1)
        emit selectedByUser(m_selectedSession);
}

void SessionListPanel::fillMenu(QMenu *menu, const QModelIndex &index)
{
    const SessionRow *row = m_model->at(index);
    if (row && row->isGroup) {
        const bool isFirst = row->depth == 0;
        if (!isFirst || m_columns->shown() != GroupView::Tabs)
            menu->addAction(row->isCollapsed ? tr("Expand") : tr("Collapse"), this,
                            [this, path = row->path, isCollapsed = row->isCollapsed] {
                                collapse(path, !isCollapsed);
                            });
        QAction *pinned = menu->addAction(
            m_columns->isOn() && isFirst ? tr("Pin to the Left") : tr("Pin to Top"), this,
            [this, path = row->path, isPinned = row->isPinned] { pin(path, !isPinned); });
        pinned->setObjectName(u"pinGroup"_s);
        pinned->setCheckable(true);
        pinned->setChecked(row->isPinned);
        SessionCommands::addGroup(menu, collector(), *row);
        menu->addSeparator();
    } else if (row) {
        const QList<SessionPointer> sessions = selected();
        if (sessions.size() == 1) {
            const Session &session = sessions.first()->session;
            QAction *details = menu->addAction(
                tr("Details..."), this, [this, id = session.id] { services().windows.open(id); });
            menu->setDefaultAction(details);
            SessionCommands::addOpen(menu, collector(), session);
            SessionCommands::addProjectPages(menu, collector(), session);
            SessionCommands::addLinks(menu, session);
            menu->addSeparator();
        }
        SessionCommands::addTitle(menu, collector(), sessions);
        SessionCommands::addCategory(menu, collector(), sessions);
        if (sessions.size() == 1)
            SessionCommands::addProjectCategory(menu, collector(),
                                                sessions.first()->session.project);
        SessionCommands::addAttention(menu, collector(), sessions);
        SessionCommands::addAside(menu, collector(), sessions);
        SessionCommands::addArchive(menu, collector(), sessions);
        if (sessions.size() == 1)
            SessionCommands::addLooks(menu, collector(),
                                      FieldPills::fieldsOf(sessions.first()->session));
        menu->addSeparator();
    }
    const qsizetype tabLevels = m_columns->shown() == GroupView::Tabs ? 1 : 0;
    if (m_model->settings().group.size() > tabLevels) {
        const auto all = [&](const QString &text, bool areCollapsed) {
            menu->addAction(text, this, [this, areCollapsed] {
                m_model->setAllCollapsed(areCollapsed);
                emit settingsChanged();
            });
        };
        all(tr("Expand All Groups"), false);
        all(tr("Collapse All Groups"), true);
    }
}

} // namespace highraven
