#include "ui/panels/DataPanel.h"

#include "ui/CollectorCommands.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/Texts.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/style/Icons.h"
#include "ui/style/MessageView.h"
#include "ui/style/NoteBar.h"

#include <QMenu>
#include <QPushButton>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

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
    connect(m_filterButton, &QToolButton::clicked, this, [this] { editSettings(); });

    connect(&services.data, &CollectorData::stateChanged, this, &DataPanel::updateState);
    connect(&services.data, &CollectorData::reloaded, this, &DataPanel::updateState);
    connect(&services.data, &CollectorData::categoriesChanged, this, &DataPanel::updateState);
}

// The cell's header gives the button back without a parent.
DataPanel::~DataPanel()
{
    delete m_filterButton;
}

void DataPanel::setList(RowListView *list)
{
    m_list = list;
    m_stack->addWidget(list);
}

QWidget *DataPanel::headerWidget()
{
    return m_filterButton;
}

void DataPanel::addMenuActions(QMenu *menu)
{
    QAction *edit = menu->addAction(tr("Filter..."), this, [this] { editSettings(); });
    edit->setObjectName(u"editFilter"_s);
    addSaveActions(menu);
}

void DataPanel::addSaveActions(QMenu *menu)
{
    const bool isChanged = !isSaved();
    QAction *save =
        menu->addAction(tr("Save Changes"), this, [this] { change(settings(), Keep::Saved); });
    save->setObjectName(u"saveSettings"_s);
    save->setEnabled(isChanged);
    QAction *revert = menu->addAction(tr("Revert to Saved"), this, [this] { change(saved()); });
    revert->setObjectName(u"revertSettings"_s);
    revert->setEnabled(isChanged);
}

void DataPanel::setSaved(const QJsonObject &settings)
{
    PanelWidget::setSaved(settings);
    updateState();
}

void DataPanel::setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick)
{
    m_dashboardFilter = SessionFilter::fromJson(dashboard);
    m_quickFilter = SessionFilter::fromJson(quick);
    applyFilter();
    updateState();
}

SessionFilter DataPanel::outerFilter() const
{
    return usesDashboardFilter() ? m_dashboardFilter.narrowedBy(m_quickFilter) : m_quickFilter;
}

QString DataPanel::filterToolTip() const
{
    QStringList lines{filter().isEmpty() ? tr("Filter")
                                         : tr("Filter: %1").arg(texts::filter(filter()))};
    if (!m_dashboardFilter.isEmpty())
        lines << (usesDashboardFilter()
                      ? tr("The dashboard's: %1").arg(texts::filter(m_dashboardFilter))
                      : tr("Does without the dashboard's filter"));
    if (!m_quickFilter.isEmpty())
        lines << tr("Quick filters: %1").arg(texts::filter(m_quickFilter));
    if (!isSaved())
        lines << tr("Changed, and not saved");
    return lines.join(u'\n');
}

DataPanel::Message DataPanel::filteredAway() const
{
    if (!m_quickFilter.isEmpty())
        return {tr("Nothing here matches the quick filters"), texts::filter(m_quickFilter), false};
    if (filter().isEmpty() && usesDashboardFilter() && !m_dashboardFilter.isEmpty())
        return {tr("Nothing here matches the dashboard's filter"), texts::filter(m_dashboardFilter),
                false};
    return {};
}

void DataPanel::change(const QJsonObject &settings, Keep keep)
{
    if (keep == Keep::Saved)
        setSaved(settings);
    setSettings(settings);
    emit settingsChanged();
}

void DataPanel::editFilter(FilterSettings settings, const QList<GroupLevel> &columns)
{
    PanelSettingsDialog dialog(collector(), settings, FilterSettings::fromJson(saved()), columns,
                               window());
    if (dialog.exec() != QDialog::Accepted)
        return;
    change(dialog.filterSettings().toJson(), dialog.isToSave() ? Keep::Saved : Keep::UntilTheEnd);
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
    const bool isFiltered = !wholeFilter().isEmpty();
    m_filterButton->setIcon(icons::icon(isFiltered ? icons::Icon::FilterOn : icons::Icon::Filter));
    m_filterButton->setToolTip(filterToolTip());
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
        auto *view = new MessageView({}, message.title, message.text);
        view->setObjectName(u"emptyPanel"_s);
        if (message.isFiltered) {
            auto *change = new QPushButton(tr("Change Filter..."));
            // Later: the form can change the text, which this button goes with.
            connect(
                change, &QPushButton::clicked, this, [this] { editSettings(); },
                Qt::QueuedConnection);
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
    PanelWidget::showEvent(event);
}

void DataPanel::hideEvent(QHideEvent *event)
{
    setActive(false);
    PanelWidget::hideEvent(event);
}

} // namespace highraven
