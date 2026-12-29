#include "ui/panels/SessionCountsPanel.h"

#include "ui/data/SessionCounts.h"
#include "ui/data/Texts.h"
#include "ui/rows/CountsBoard.h"
#include "ui/sessions/FilterAround.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionCommands.h"

#include <QActionGroup>
#include <QMenu>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionCountsPanel::SessionCountsPanel(const PanelServices &services, QWidget *parent)
    : DataPanel(services, parent), m_counts(new SessionCounts(services.data, this))
{
    m_board = new CountsBoard(m_counts->groups(), services.data.groupColors(),
                              services.data.looks(), this);
    m_board->setObjectName(u"countsBoard"_s);
    m_board->setAccessibleName(tr("Session counts"));
    setList(m_board);
    setFocusProxy(m_board);
    connect(m_counts, &SessionCounts::changed, this, [this] {
        m_board->showAgain();
        updateState();
        emit countsChanged();
    });
    connect(&services.data, &CollectorData::groupColorsChanged, m_board, &CountsBoard::showAgain);
    connect(&services.data, &CollectorData::looksChanged, m_board, &CountsBoard::showAgain);
    m_board->setClickable(true);
    connect(m_board, &CountsBoard::clicked, this,
            [this](const SessionRow &group, const QColor &color) {
                emit collector().flashWanted(m_counts -> sessionsOf(group),
                                             color.isValid() ? color.name() : QString());
            });
    connect(m_board, &CountsBoard::menuWanted, this,
            [this](const SessionRow &group, const QPoint &position) {
                QMenu menu(this);
                fillMenu(&menu, group);
                menu.exec(position);
            });
}

void SessionCountsPanel::setSettings(const QJsonObject &settings)
{
    m_settings = SessionCountsSettings::fromJson(settings);
    m_board->setView(m_settings.view);
    m_board->setCentered(m_settings.centered);
    m_board->setIcons(m_settings.groupIcons);
    m_counts->setGroup(m_settings.group);
    takeFilter();
}

QString SessionCountsPanel::counts() const
{
    return texts::counts(m_counts->groups().sessionCount, m_counts->groups().needsInputCount);
}

void SessionCountsPanel::edit()
{
    PanelSettingsDialog dialog(collector(), m_settings, window(), look(), filterAround());
    if (dialog.exec() == QDialog::Accepted)
        take(dialog, dialog.countsSettings().toJson());
}

void SessionCountsPanel::fillCellMenu(QMenu *menu)
{
    QMenu *all = menu->addMenu(tr("Show As"));
    all->setObjectName(u"countsViews"_s);
    auto *group = new QActionGroup(all);
    for (const CountsView view : kCountsViews) {
        QAction *action = all->addAction(nameOf(view), this, [this, view] {
            SessionCountsSettings settings = m_settings;
            settings.view = view;
            setSettings(settings.toJson());
            emit settingsChanged();
        });
        action->setCheckable(true);
        action->setChecked(view == m_settings.view);
        group->addAction(action);
    }
}

void SessionCountsPanel::fillMenu(QMenu *menu, const SessionRow &group)
{
    SessionCommands::addGroup(menu, collector(), group);
}

PanelFilter SessionCountsPanel::ownFilter() const
{
    return {m_settings.filter, m_settings.usesDashboardFilter, m_settings.archived,
            m_settings.onlyArchived};
}

void SessionCountsPanel::applyFilter()
{
    m_counts->setFilter(panelFilter(), outerFilter());
}

void SessionCountsPanel::setActive(bool active)
{
    m_counts->setActive(active);
}

bool SessionCountsPanel::isEmpty() const
{
    return m_counts->groups().sessionCount == 0;
}

} // namespace highraven
