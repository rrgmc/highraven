#include "ui/panels/SessionListPanel.h"

#include "ui/data/Texts.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionWindows.h"

#include <QGuiApplication>
#include <QMenu>

#include <algorithm>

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
    // Onto the group of another category. The model says where a session can go.
    m_view->setDragDropMode(QAbstractItemView::DragDrop);
    m_view->setDefaultDropAction(Qt::MoveAction);
    m_view->setDragDropOverwriteMode(true); // onto a row, not between two
    setList(m_view);
    setFocusProxy(m_view);

    connect(m_view, &QListView::clicked, this, [this](const QModelIndex &index) {
        // Not while several are being chosen.
        if (QGuiApplication::keyboardModifiers() == Qt::NoModifier)
            toggle(index);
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
    connect(m_model, &SessionListModel::countsChanged, this, &PanelWidget::countsChanged);
    connect(m_model, &RowModel::updated, this, &SessionListPanel::updateState);
    // The ages go on in the rows that are in sight, and stand still without a collector.
    const auto repaint = [this] { m_view->viewport()->update(); };
    connect(&services.data, &CollectorData::clockTicked, m_view, &RowListView::showTimeAgain);
    connect(&services.data, &CollectorData::stateChanged, this, repaint);
    connect(&services.data, &CollectorData::symbolLookChanged, this, repaint);
    connect(&services.data, &CollectorData::titlesBelowChanged, m_view, &RowListView::placeAgain);
    connect(&services.data, &CollectorData::looksChanged, this, repaint);
    // One row can make the columns of all wider.
    connect(m_model, &RowModel::updated, this, repaint);
}

void SessionListPanel::setSettings(const QJsonObject &settings)
{
    const auto hadTitlesBelow = m_model->settings().titlesBelow;
    m_model->setSettings(SessionListSettings::fromJson(settings));
    if (m_model->settings().titlesBelow != hadTitlesBelow)
        m_view->placeAgain();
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

DataPanel::Message SessionListPanel::emptyMessage() const
{
    if (collector().sessions().isEmpty())
        return {tr("No sessions yet"), tr("They show here as soon as an agent starts one."), false};
    if (!collector().search().isEmpty())
        return {tr("No session has \u201C%1\u201D").arg(collector().search().text()),
                tr("Searched in the sessions that the filter lets in."), false};
    if (wholeFilter().isEmpty())
        return {tr("No sessions"), tr("The archived ones are hidden."), true};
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
        menu->addSeparator();
    } else if (row) {
        const QList<SessionPointer> sessions = selected();
        if (sessions.size() == 1) {
            const Session &session = sessions.first()->session;
            QAction *details = menu->addAction(
                tr("Details..."), this, [this, id = session.id] { services().windows.open(id); });
            menu->setDefaultAction(details);
            SessionCommands::addOpen(menu, collector(), session);
            SessionCommands::addPulls(menu, session);
            SessionCommands::addRepositories(menu, session);
            menu->addSeparator();
        }
        SessionCommands::addCategory(menu, collector(), sessions);
        if (sessions.size() == 1)
            SessionCommands::addProjectCategory(menu, collector(),
                                                sessions.first()->session.project);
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
