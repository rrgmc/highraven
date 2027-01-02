#include "ui/panels/DataPanel.h"

#include "mirante/look/MessageView.h"
#include "mirante/look/PlainText.h"
#include "ui/CollectorCommands.h"
#include "ui/data/Texts.h"
#include "ui/rows/FilterIcons.h"
#include "ui/sessions/FilterAround.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/style/Icons.h"
#include "ui/style/NoteBar.h"

#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Where a dialog of the panel goes. A pop-up closes, and what it opened from has the dialog.
QWidget *windowFor(const QWidget *panel)
{
    QWidget *window = panel->window();
    while (window->windowType() == Qt::Popup && window->parentWidget()) {
        window->close();
        window = window->parentWidget()->window();
    }
    return window;
}

} // namespace

DataPanel::DataPanel(const PanelServices &services, QWidget *parent)
    : PanelWidget(parent), m_services(services)
{
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_note = new NoteBar(10, this);
    column->addWidget(m_note);
    m_top = new QVBoxLayout;
    column->addLayout(m_top);
    m_stack = new QStackedWidget(this);
    column->addWidget(m_stack, 1);

    m_filterButton = new QToolButton(this);
    m_filterButton->setObjectName(u"filterButton"_s);
    m_filterButton->setAutoRaise(true);
    m_filterButton->setIcon(icons::icon(icons::Icon::Filter));
    m_filterButton->setFocusPolicy(Qt::TabFocus);
    m_filterButton->setAccessibleName(tr("Filter"));
    connect(m_filterButton, &QToolButton::clicked, this, [this] { edit(); });

    connect(&services.data, &CollectorData::stateChanged, this, &DataPanel::updateState);
    connect(&services.data, &CollectorData::reloaded, this, &DataPanel::updateState);
    connect(&services.data, &CollectorData::categoriesChanged, this, &DataPanel::updateState);
    // A filter by a level has its name.
    connect(&services.data, &CollectorData::attentionChanged, this, &DataPanel::updateState);
}

// The cell's header gives the button back without a parent.
DataPanel::~DataPanel()
{
    delete m_filterButton;
}

void DataPanel::setList(QWidget *list)
{
    m_list = list;
    m_stack->addWidget(list);
}

QWidget *DataPanel::headerWidget()
{
    return m_filterButton;
}

void DataPanel::setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick)
{
    m_dashboardFilter = partOf(SessionFilter::fromJson(dashboard));
    m_quickFilter = partOf(SessionFilter::fromJson(quick));
    applyFilter();
    updateState();
}

void DataPanel::setDashboardPanels(const QList<mirante::DashboardPanel> &panels)
{
    m_others.clear();
    QStringList names;
    for (const mirante::DashboardPanel &panel : panels) {
        if (auto *other = qobject_cast<DataPanel *>(panel.widget)) {
            m_others.append({panel.id, panel.name, other});
            names << panel.name;
        }
    }
    names = mirante::toldApart(names);
    for (qsizetype i = 0; i < m_others.size(); ++i)
        m_others[i].name = names.at(i);
    m_others.removeIf([this](const Other &other) { return other.panel == this; });
    takeFilter();
}

const DataPanel::Other *DataPanel::chosen() const
{
    const QString id = filterFrom();
    const auto found = std::ranges::find_if(
        m_others, [&id](const Other &other) { return other.id == id && other.panel; });
    return !id.isEmpty() && found != m_others.cend() ? &*found : nullptr;
}

const DataPanel *DataPanel::filterPanel() const
{
    QList<const DataPanel *> seen{this};
    while (const Other *next = seen.last()->chosen()) {
        if (seen.contains(next->panel)) // they go round in a circle
            return this;
        seen << next->panel;
    }
    return seen.last();
}

bool DataPanel::isFollowedBy(const DataPanel *other) const
{
    QList<const DataPanel *> seen{other};
    while (const Other *next = seen.last()->chosen()) {
        if (next->panel == this)
            return true;
        if (seen.contains(next->panel))
            return false;
        seen << next->panel;
    }
    return false;
}

PanelFilter DataPanel::panelFilter() const
{
    PanelFilter filter = filterPanel()->ownFilter();
    filter.filter = partOf(filter.filter);
    return filter;
}

std::optional<PanelFilter> DataPanel::takenFilter() const
{
    return filterPanel() == this ? std::nullopt : std::optional(panelFilter());
}

void DataPanel::takeFilter()
{
    const Other *wanted = chosen();
    DataPanel *followed = wanted ? wanted->panel.data() : nullptr;
    bool isNew = false;
    if (followed != m_followed) {
        if (m_followed)
            disconnect(m_followed, &DataPanel::filterChanged, this, &DataPanel::takeFilter);
        m_followed = followed;
        if (followed)
            connect(followed, &DataPanel::filterChanged, this, &DataPanel::takeFilter);
        isNew = true;
    }
    applyFilter();
    updateState();
    const PanelFilter now = panelFilter();
    const DataPanel *from = filterPanel();
    // Only a change is told, so that those that go round in a circle come to an end.
    if (!isNew && now == m_toldFilter && from == m_toldPanel)
        return;
    m_toldFilter = now;
    m_toldPanel = from;
    emit filterChanged();
}

FilterAround DataPanel::filterAround() const
{
    FilterAround around;
    around.faceOf = [&data = collector()](const texts::FilterPart &part) {
        return filtericons::faceOf(part.field, part.value, data.looks(), data.attention());
    };
    around.chosen = filterFrom();
    around.dashboard = texts::filterParts(m_dashboardFilter, collector().attention());
    for (const Other &other : m_others) {
        if (other.panel && !isFollowedBy(other.panel))
            around.sources.append({other.id, other.name, other.panel->filterParts(),
                                   other.panel->panelFilter().usesDashboardFilter});
    }
    return around;
}

QList<texts::FilterPart> DataPanel::filterParts() const
{
    const PanelFilter now = panelFilter();
    QList<texts::FilterPart> parts = texts::filterParts(now.filter, collector().attention());
    if (now.onlyArchived && knowsHidden())
        parts.prepend({tr("hidden"), false});
    return parts;
}

QString DataPanel::filterText(texts::ProjectNames projects) const
{
    const PanelFilter now = panelFilter();
    const QString text = texts::filter(now.filter, collector().attention(), projects);
    if (!now.onlyArchived || !knowsHidden())
        return text;
    return text.isEmpty() ? tr("hidden") : tr("hidden, %1").arg(text);
}

SessionFilter DataPanel::outerFilter() const
{
    return panelFilter().usesDashboardFilter ? m_dashboardFilter.narrowedBy(m_quickFilter)
                                             : m_quickFilter;
}

QString DataPanel::filterToolTip() const
{
    using enum texts::ProjectNames;
    const AttentionChoices &attention = collector().attention();
    const QString text = filterText(Full);
    QStringList lines{text.isEmpty() ? tr("Filter") : tr("Filter: %1").arg(text)};
    if (const Other *from = chosen(); from && filterPanel() != this)
        lines << tr("It is that of the panel \"%1\"").arg(from->name);
    else if (!filterFrom().isEmpty())
        lines << tr("It is the panel's own: the one whose filter it used is not here");
    if (!m_dashboardFilter.isEmpty())
        lines << (panelFilter().usesDashboardFilter
                      ? tr("The dashboard's: %1")
                            .arg(texts::filter(m_dashboardFilter, attention, Full))
                      : tr("Does without the dashboard's filter"));
    if (!m_quickFilter.isEmpty())
        lines << tr("Quick filters: %1").arg(texts::filter(m_quickFilter, attention, Full));
    return lines.join(u'\n');
}

DataPanel::Message DataPanel::filteredAway() const
{
    // A filter that is kept, the panel's or the dashboard's, is often empty and says nothing.
    if (m_quickFilter.isEmpty() || !filterText().isEmpty())
        return {};
    return {tr("Nothing here matches the quick filters"),
            texts::filter(m_quickFilter, collector().attention()), false};
}

DataPanel::Message DataPanel::noSessions() const
{
    if (collector().sessions().isEmpty())
        return {tr("No sessions yet"), tr("They show here as soon as an agent starts one."), false};
    if (!collector().search().isEmpty())
        return {tr("No session has \u201C%1\u201D").arg(collector().search().text()),
                tr("Searched in the sessions that the filter lets in."), false};
    if (!isFiltered())
        return {tr("No sessions"), tr("Those with the status \"Hidden\" are left out."), true};
    return {};
}

void DataPanel::editFilter(const FilterSettings &settings, const QList<GroupLevel> &columns)
{
    PanelSettingsDialog dialog(collector(), settings, columns, window(), look(), filterAround());
    if (dialog.exec() == QDialog::Accepted)
        take(dialog, dialog.filterSettings().toJson());
}

void DataPanel::take(const PanelSettingsDialog &dialog, const QJsonObject &settings)
{
    setSettings(settings);
    emit settingsChanged();
    if (dialog.look())
        changeLook(*dialog.look());
}

QString DataPanel::note() const
{
    const CollectorData &known = m_services.data;
    QStringList parts;
    if (known.isLoaded() && !known.isLive()) {
        parts << texts::notLive(known, currentTime());
    } else if (const QString problem = error(); !problem.isEmpty()) {
        parts << problem;
    }
    if (const QStringList missing = known.missingCategories(wholeFilter()); !missing.isEmpty()) {
        parts << (missing.size() == 1 ? tr("%1 has no category \"%2\".")
                                      : tr("%1 has none of the categories \"%2\"."))
                     .arg(known.collectorName(), missing.join("\", \""_L1));
    }
    return parts.join(u' ');
}

void DataPanel::updateState()
{
    const bool isFiltered = this->isFiltered();
    m_filterButton->setIcon(icons::icon(isFiltered ? icons::Icon::FilterOn : icons::Icon::Filter));
    m_filterButton->setToolTip(mirante::plainToolTip(filterToolTip()));
    const QString text = note();
    m_note->setText(text);
    m_note->setVisible(!text.isEmpty());

    if (!isEmpty()) {
        m_stack->setCurrentWidget(m_list);
        return;
    }
    const CollectorData &known = m_services.data;
    const auto state = known.client().state();
    Message message;
    if (known.isLoaded() && isLoaded()) {
        message = emptyMessage();
        if (message.title.isEmpty())
            message = filteredAway();
        if (message.title.isEmpty()) {
            m_stack->setCurrentWidget(m_list);
            return;
        }
    } else if (state == CollectorClient::State::Connecting ||
               state == CollectorClient::State::Connected)
        message.title = tr("Loading...");
    else if (state == CollectorClient::State::Paused)
        message = {tr("Paused"), tr("Nothing is loaded until you resume."), false};
    else if (state == CollectorClient::State::NoCollector)
        message = {tr("No collector"), known.client().problem(), false};
    else
        message = {tr("%1 does not answer").arg(known.collectorName()), known.client().problem(),
                   false};

    const QString shown = message.title + u'\n' + message.text;
    if (!m_message || m_shownMessage != shown) {
        delete m_message;
        auto *view = new mirante::MessageView({}, message.title, message.text);
        view->setObjectName(u"emptyPanel"_s);
        if (message.isFiltered) {
            auto *change = new QPushButton(tr("Change Filter..."));
            // Later: the form can change the text, which this button goes with.
            connect(change, &QPushButton::clicked, this, [this] { edit(); }, Qt::QueuedConnection);
            view->addWidget(change);
        }
        if (state == CollectorClient::State::Paused) {
            auto *resume = new QPushButton(CollectorCommands::pauseText(true));
            resume->setObjectName(u"resume"_s);
            connect(
                resume, &QPushButton::clicked, this, [this] { m_services.data.setPaused(false); },
                Qt::QueuedConnection);
            view->addWidget(resume);
        }
        // The way in, for a computer that has none, or that was taken off the list.
        if ((state == CollectorClient::State::NoCollector ||
             state == CollectorClient::State::Refused) &&
            CollectorCommands::canConnect(m_services.data)) {
            auto *connectTo = new QPushButton(tr("Connect to a Collector..."));
            connectTo->setObjectName(u"connectCollector"_s);
            connect(
                connectTo, &QPushButton::clicked, this,
                [this] { CollectorCommands::connectTo(m_services.data, windowFor(this)); },
                Qt::QueuedConnection);
            view->addWidget(connectTo);
        }
        m_message = view;
        m_shownMessage = shown;
        m_stack->addWidget(view);
    }
    m_stack->setCurrentWidget(m_message);
}

void DataPanel::showEvent(QShowEvent *event)
{
    setActive(true);
    updateState();
    mirante::PanelWidget::showEvent(event);
}

void DataPanel::hideEvent(QHideEvent *event)
{
    setActive(false);
    mirante::PanelWidget::hideEvent(event);
}

} // namespace highraven
