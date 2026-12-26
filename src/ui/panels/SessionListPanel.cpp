#include "ui/panels/SessionListPanel.h"

#include "ui/data/Texts.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/sessions/SessionSide.h"
#include "ui/sessions/SessionWindows.h"

#include <QActionGroup>
#include <QGuiApplication>
#include <QMenu>
#include <QShortcut>
#include <QSplitter>
#include <QStyleHints>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kBothFit = 720; // the list and the details beside each other

} // namespace

SessionListPanel::SessionListPanel(const PanelServices &services, QWidget *parent)
    : DataPanel(services, parent), m_model(new SessionListModel(services.data, this))
{
    m_model->setActive(false); // until it is shown
    m_view = new RowListView(m_model, new SessionDelegate(*m_model, services.data, this), this);
    m_view->setObjectName(u"sessionList"_s);
    m_view->setAccessibleName(tr("Sessions"));
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    // Onto the group of another category. The model says where a session can go.
    m_view->setDragDropMode(QAbstractItemView::DragDrop);
    m_view->setDefaultDropAction(Qt::MoveAction);
    m_view->setDragDropOverwriteMode(true); // onto a row, not between two
    m_side = new SessionSide(services.data, this);
    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(u"detailsSplitter"_s);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_view);
    m_splitter->addWidget(m_side);
    setList(m_splitter);
    setFocusProxy(m_view);

    connect(m_splitter, &QSplitter::splitterMoved, this, [this] {
        const QList<int> sizes = m_splitter->sizes();
        if (const int both = sizes.at(0) + sizes.at(1); both > 0)
            m_model->setDetailsShare(std::clamp(100 * sizes.at(1) / both, 10, 90));
        emit settingsChanged();
    });
    connect(m_side, &SessionSide::closed, this, [this] {
        m_closeSide->setEnabled(false);
        m_view->show();
        m_splitter->setSizes({m_splitter->width(), 0});
        m_view->setFocus();
    });
    connect(m_side, &SessionSide::windowWanted, this,
            [this](const QString &session) { this->services().windows.open(session); });
    m_closeSide = new QShortcut(Qt::Key_Escape, this, m_side, &SessionSide::close,
                                Qt::WidgetWithChildrenShortcut);
    m_closeSide->setEnabled(false);
    m_view->viewport()->installEventFilter(this);
    m_besideSoon.setSingleShot(true);
    connect(&m_besideSoon, &QTimer::timeout, this, [this] { showBeside(m_clicked); });
    connect(m_view, &RowListView::currentMoved, this, [this](const QModelIndex &index) {
        if (const SessionRow *row = m_model->at(index); row && row->session && m_side->isOpen())
            m_side->show(row->session->session.id);
    });

    connect(m_view, &QListView::clicked, this, [this](const QModelIndex &index) {
        // Not while several are being chosen.
        if (QGuiApplication::keyboardModifiers() == Qt::NoModifier)
            click(index);
    });
    connect(m_view, &QListView::clicked, this, [this] {
        emit selectedSessionPicked();
        tellSelectedByUser();
    });
    connect(m_view, &RowListView::rowOpened, this, &SessionListPanel::open);
    connect(m_view, &RowListView::middleClicked, this,
            [this](const QModelIndex &index, Qt::KeyboardModifiers modifiers) {
                if (const SessionRow *row = m_model->at(index); row && row->session)
                    SessionCommands::openAtMiddleClick(collector(), row->session->session.id,
                                                       modifiers);
            });
    connect(m_view, &RowListView::returnPressed, this, [this](const QModelIndex &index) {
        const SessionRow *row = m_model->at(index);
        if (row && row->isGroup)
            toggle(index);
        else
            open(index);
    });
    connect(m_view, &RowListView::expandRequested, this,
            [this](const QModelIndex &index, bool isExpanded) {
                const SessionRow *row = m_model->at(index);
                if (row && row->isGroup && row->isCollapsed == isExpanded)
                    toggle(index);
            });
    connect(m_view, &QWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        QMenu menu(this);
        fillMenu(&menu, m_view->indexAt(position));
        menu.exec(m_view->viewport()->mapToGlobal(position));
    });
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &SessionListPanel::takeSelection);
    // When the model starts again, a selected row that is gone tells nothing.
    connect(m_model, &RowModel::aboutToUpdate, this, [this] { m_areRowsChanging = true; });
    connect(m_model, &RowModel::updated, this, [this] {
        takeSelection();
        m_areRowsChanging = false;
    });
    connect(m_model, &SessionListModel::countsChanged, this, &PanelWidget::countsChanged);
    connect(m_model, &RowModel::updated, this, &SessionListPanel::updateState);
    // The ages go on in the rows that are in sight, and stand still without a collector.
    const auto repaint = [this] { m_view->viewport()->update(); };
    connect(&services.data, &CollectorData::clockTicked, m_view, &RowListView::showTimeAgain);
    connect(&services.data, &CollectorData::stateChanged, this, repaint);
    connect(m_model, &SessionListModel::lookChanged, m_view, &RowListView::placeAgain);
    connect(&services.data, &CollectorData::looksChanged, this, repaint);
    connect(&services.data, &CollectorData::attentionChanged, this, repaint);
    connect(&services.data, &CollectorData::groupColorsChanged, this, repaint);
    connect(&services.data, &CollectorData::noticesChanged, this, repaint);
    // One row can make the columns of all wider.
    connect(m_model, &RowModel::updated, this, repaint);
}

void SessionListPanel::setSettings(const QJsonObject &settings)
{
    m_model->setSettings(SessionListSettings::fromJson(settings));
    m_view->viewport()->update(); // the colors are in no row
    if (!m_model->settings().detailsBeside)
        m_side->close();
    placeSide();
    applyFilter(); // it may do without the dashboard's now
    updateState();
}

QString SessionListPanel::counts() const
{
    if (m_model->sessionCount() == 0)
        return {};
    const QString all = QString::number(m_model->sessionCount());
    return m_model->needsInputCount() > 0
               ? all + u" · "_s + texts::needInput(m_model->needsInputCount())
               : all;
}

void SessionListPanel::edit()
{
    PanelSettingsDialog dialog(collector(), m_model->settings(), window(), look());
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

QString SessionListPanel::filterText() const
{
    const QString text = DataPanel::filterText();
    if (!m_model->settings().onlyArchived)
        return text;
    return text.isEmpty() ? tr("hidden") : tr("hidden, %1").arg(text);
}

DataPanel::Message SessionListPanel::emptyMessage() const
{
    if (collector().sessions().isEmpty())
        return {tr("No sessions yet"), tr("They show here as soon as an agent starts one."), false};
    if (!collector().search().isEmpty())
        return {tr("No session has \u201C%1\u201D").arg(collector().search().text()),
                tr("Searched in the sessions that the filter lets in."), false};
    if (!isFiltered())
        return {tr("No sessions"), tr("Those with the work status \"Hidden\" are left out."), true};
    return {};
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

void SessionListPanel::click(const QModelIndex &index)
{
    toggle(index);
    const SessionRow *row = m_model->at(index);
    if (!row || !row->session || !showsBeside() || m_view->isOnLink())
        return;
    // Over the list they would take the second click of a double click.
    m_clicked = row->session->session.id;
    if (isNarrow())
        m_besideSoon.start(QGuiApplication::styleHints()->mouseDoubleClickInterval());
    else {
        m_hasClickOpenedSide = !m_side->isOpen();
        showBeside(m_clicked);
    }
}

// The details make the list narrower, and its rows higher. So the second click of a double click
// can be on another row than the first one, which is the one that was meant.
bool SessionListPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view->viewport() && (event->type() == QEvent::MouseButtonPress ||
                                          event->type() == QEvent::MouseButtonDblClick)) {
        const bool hasOpened = std::exchange(m_hasClickOpenedSide, false);
        if (hasOpened && event->type() == QEvent::MouseButtonDblClick && m_side->isOpen()) {
            m_side->close();
            services().windows.open(m_clicked);
            return true;
        }
    }
    return DataPanel::eventFilter(watched, event);
}

bool SessionListPanel::isNarrow() const
{
    return width() < kBothFit;
}

void SessionListPanel::showBeside(const QString &session)
{
    m_side->show(session);
    m_closeSide->setEnabled(true);
    placeSide();
}

void SessionListPanel::placeSide()
{
    if (!m_side->isOpen())
        return;
    const bool isOver = isNarrow();
    const bool hadFocus = m_view->hasFocus();
    m_view->setVisible(!isOver);
    if (isOver && hadFocus)
        m_side->setFocus(); // so that Esc still closes them
    const int share = isOver ? 100 : m_model->settings().detailsShare;
    const int all = std::max(m_splitter->width() - m_splitter->handleWidth(), 2);
    m_splitter->setSizes({all - all * share / 100, all * share / 100});
}

void SessionListPanel::resizeEvent(QResizeEvent *event)
{
    DataPanel::resizeEvent(event);
    placeSide();
}

void SessionListPanel::showSession(const QString &session)
{
    if (m_model->expandTo(session))
        emit settingsChanged();
    const QModelIndex index = m_model->index(m_model->rowOf(session), 0);
    if (!index.isValid())
        return;
    m_view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    m_view->scrollTo(index);
    m_view->setFocus();
    emit selectedSessionPicked();
    tellSelectedByUser();
    if (showsBeside())
        showBeside(session);
}

void SessionListPanel::open(const QModelIndex &index)
{
    m_besideSoon.stop();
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

void SessionListPanel::addDetailsPanel()
{
    ++m_detailsPanels;
    m_besideSoon.stop();
    m_side->close();
}

void SessionListPanel::fillMenu(QMenu *menu, const QModelIndex &index)
{
    const SessionRow *row = m_model->at(index);
    if (row && row->isGroup) {
        menu->addAction(row->isCollapsed ? tr("Expand") : tr("Collapse"), this,
                        [this, path = row->path, isCollapsed = row->isCollapsed] {
                            collapse(path, !isCollapsed);
                        });
        QAction *pinned = menu->addAction(
            tr("Pin to Top"), this,
            [this, path = row->path, isPinned = row->isPinned] { pin(path, !isPinned); });
        pinned->setObjectName(u"pinGroup"_s);
        pinned->setCheckable(true);
        pinned->setChecked(row->isPinned);
        if (row->level == GroupLevel::Project)
            SessionCommands::addProjectCategory(menu, collector(), row->value);
        if (!row->value.isEmpty() &&
            (row->level == GroupLevel::Project || row->level == GroupLevel::Machine ||
             row->level == GroupLevel::Account || row->level == GroupLevel::Agent))
            SessionCommands::addLooks(menu, collector(), {{row->level, row->value}});
        SessionCommands::addGroupColor(menu, collector(), row->level, row->value);
        menu->addSeparator();
    } else if (row) {
        const QList<SessionPointer> sessions = selected();
        if (sessions.size() == 1) {
            const Session &session = sessions.first()->session;
            QAction *details = menu->addAction(
                tr("Details..."), this, [this, id = session.id] { services().windows.open(id); });
            menu->setDefaultAction(details);
            SessionCommands::addOpen(menu, collector(), session);
            SessionCommands::addLinks(menu, session);
            menu->addSeparator();
        }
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
    if (!m_model->settings().group.isEmpty()) {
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
