#include "ui/panels/SessionListPanel.h"

#include "ui/data/Texts.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionWindows.h"

#include <QActionGroup>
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
    connect(&services.data, &CollectorData::clockTicked, this, repaint);
    connect(&services.data, &CollectorData::stateChanged, this, repaint);
    connect(&services.data, &CollectorData::symbolLookChanged, this, repaint);
    connect(&services.data, &CollectorData::looksChanged, this, repaint);
    // One row can make the columns of all wider.
    connect(m_model, &RowModel::updated, this, repaint);
}

void SessionListPanel::setSettings(const QJsonObject &settings)
{
    m_model->setSettings(SessionListSettings::fromJson(settings));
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

void SessionListPanel::editSettings()
{
    PanelSettingsDialog dialog(collector(), m_model->settings(),
                               SessionListSettings::fromJson(saved()), window());
    if (dialog.exec() != QDialog::Accepted)
        return;
    change(dialog.settings().toJson(), dialog.isToSave() ? Keep::Saved : Keep::UntilTheEnd);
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
    saveAtOnce(u"collapsed"_s);
}

void SessionListPanel::pin(const QString &path, bool isPinned)
{
    m_model->setPinned(path, isPinned);
    saveAtOnce(u"pinned"_s);
}

// At once, and nothing else with it: which groups are open, or pinned, is no choice to think about
// twice.
void SessionListPanel::saveAtOnce(const QString &key)
{
    QJsonObject kept = saved();
    if (const QJsonValue value = settings().value(key); value.isUndefined())
        kept.remove(key);
    else
        kept.insert(key, value);
    setSaved(kept);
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
                saveAtOnce(u"collapsed"_s);
            });
        };
        all(tr("Expand All Groups"), false);
        all(tr("Collapse All Groups"), true);
    }
    SessionCommands::addManage(menu, collector());
}

void SessionListPanel::addMenuActions(QMenu *menu)
{
    QAction *edit = menu->addAction(tr("Filter and Groups..."), this, [this] { editSettings(); });
    edit->setObjectName(u"editFilter"_s);

    const SessionListSettings &settings = m_model->settings();
    QMenu *order = menu->addMenu(tr("Order"));
    auto *group = new QActionGroup(order);
    for (const SessionOrder choice : kSessionOrders) {
        QAction *action = order->addAction(nameOf(choice), this, [this, choice] {
            SessionListSettings changed = m_model->settings();
            changed.order = choice;
            change(changed.toJson());
        });
        action->setCheckable(true);
        action->setChecked(settings.order == choice);
        group->addAction(action);
    }
    if (canReverse(settings.order)) {
        order->addSeparator();
        auto *directions = new QActionGroup(order);
        for (const bool reversed : {false, true}) {
            QAction *action =
                order->addAction(directionName(settings.order, reversed), this, [this, reversed] {
                    SessionListSettings changed = m_model->settings();
                    changed.reversed = reversed;
                    change(changed.toJson());
                });
            action->setObjectName(reversed ? u"orderReversed"_s : u"orderForward"_s);
            action->setCheckable(true);
            action->setChecked(settings.reversed == reversed);
            directions->addAction(action);
        }
    }
    const auto add = [&](const QString &text, bool SessionListSettings::*member) {
        QAction *action = menu->addAction(text, this, [this, member] {
            SessionListSettings changed = m_model->settings();
            changed.*member = !(changed.*member);
            change(changed.toJson());
        });
        action->setCheckable(true);
        action->setChecked(settings.*member);
    };
    add(tr("Current Steps"), &SessionListSettings::tasks);
    add(tr("Summaries"), &SessionListSettings::summaries);
    add(tr("Repositories"), &SessionListSettings::repositories);
    add(tr("Pull Requests"), &SessionListSettings::pulls);
    add(tr("Context Size"), &SessionListSettings::context);
    add(tr("Times"), &SessionListSettings::times);
    add(tr("Archived Sessions"), &SessionListSettings::archived);
    addSaveActions(menu);
    SessionCommands::addManage(menu, collector());
}

} // namespace highraven
