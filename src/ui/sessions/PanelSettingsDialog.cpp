#include "ui/sessions/PanelSettingsDialog.h"

#include "dialogs/AppStyle.h"
#include "dialogs/ColourChooser.h"
#include "dialogs/TabList.h"
#include "ui/data/CollectorData.h"
#include "ui/panels/PanelLookForm.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/style/Card.h"
#include "ui/style/Icons.h"
#include "ui/style/SwitchBox.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const FilterSettings &settings,
                                         const QList<GroupLevel> &columns, QWidget *parent,
                                         const std::optional<PanelLook> &look)
    : QDialog(parent),
      m_collector(collector),
      m_isList(false),
      m_filterSettings(settings),
      m_offered(columns)
{
    build(look);
    fit();
}

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionListSettings &settings, QWidget *parent,
                                         const std::optional<PanelLook> &look)
    : QDialog(parent), m_collector(collector), m_isList(true), m_settings(settings)
{
    build(look);
    fit();
}

QCheckBox *PanelSettingsDialog::addSwitch(CardForm *form, const QString &text, const QString &name,
                                          bool isOn)
{
    auto *box = new SwitchBox(text, form);
    box->setObjectName(name);
    box->setChecked(isOn);
    form->addRow(box);
    return box;
}

QComboBox *PanelSettingsDialog::addChoice(CardForm *form, const QString &title, const QString &name,
                                          const QString &off, const QString &on, bool isOnInAll,
                                          std::optional<bool> chosen)
{
    auto *box = new QComboBox(form);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect); // in line with the groups
    // Its data is the choice, and none for the first.
    box->addItem(tr("As in Settings (%1)").arg(isOnInAll ? on : off));
    box->addItem(off, false);
    box->addItem(on, true);
    box->setCurrentIndex(chosen ? (*chosen ? 2 : 1) : 0);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    box->setToolTip(tr("In this list alone. File > Settings has it for every list."));
    form->addRow(title, box);
    return box;
}

QVBoxLayout *PanelSettingsDialog::addPage(const QString &name, const QString &title)
{
    // There can be many projects.
    auto *scroll = new QScrollArea(m_pages);
    scroll->setObjectName(name);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(16, 14, 16, 16);
    column->setSpacing(8);
    scroll->setWidget(content);
    m_pages->addTab(scroll, title);
    return column;
}

FilterForm *PanelSettingsDialog::addFilter(QVBoxLayout *column, FilterForm::Part part)
{
    QWidget *content = column->parentWidget();
    auto *hint = new QLabel(tr("Click a value to show only its sessions. Click it again to leave "
                               "them out."),
                            content);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    auto *filter = new FilterForm(
        m_collector, m_isList ? m_settings.filter : m_filterSettings.filter, part, content);
    connect(filter, &FilterForm::changed, this, &PanelSettingsDialog::markFilters);
    column->addWidget(filter);
    return filter;
}

void PanelSettingsDialog::addPages()
{
    QVBoxLayout *column = addPage(u"statePage"_s, tr("State"));
    m_stateFilter = addFilter(column, FilterForm::Part::State);
    auto *around = new CardForm(column->parentWidget());
    if (m_isList)
        m_archived =
            addSwitch(around, tr("Show archived sessions"), u"archived"_s, m_settings.archived);
    m_dashboardFilter =
        addSwitch(around, tr("Follow the dashboard's filter too"), u"dashboardFilter"_s,
                  m_isList ? m_settings.usesDashboardFilter : m_filterSettings.usesDashboardFilter);
    m_dashboardFilter->setToolTip(tr("Off, this panel also shows sessions that the filter of its "
                                     "dashboard leaves out."));
    column->addWidget(around);
    column->addStretch(1);

    column = addPage(u"placePage"_s, tr("Project and machine"));
    m_placeFilter = addFilter(column, FilterForm::Part::Place);
    column->addStretch(1);

    if (m_isList || !m_offered.isEmpty())
        addView();
    if (m_isList)
        addColours();
    if (!m_isList && m_filterSettings.count)
        addTime(*m_filterSettings.count);
}

// What the lines say, and for a session list its groups and its order.
void PanelSettingsDialog::addView()
{
    QVBoxLayout *column = addPage(u"viewPage"_s, tr("View"));
    QWidget *content = column->parentWidget();
    auto *form = new CardForm(content);
    if (m_isList) {
        m_group = new GroupEditor(m_settings.group, content);
        form->addRow(tr("Group by"), m_group);
        m_order = new QComboBox(content);
        m_order->setObjectName(u"order"_s);
        m_order->setAttribute(Qt::WA_LayoutUsesWidgetRect); // in line with the groups
        for (const SessionOrder order : kSessionOrders) {
            m_order->addItem(nameOf(order), int(order));
            if (order == m_settings.order)
                m_order->setCurrentIndex(m_order->count() - 1);
        }
        m_order->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        m_direction = new QComboBox(content);
        m_direction->setObjectName(u"direction"_s);
        m_direction->setAttribute(Qt::WA_LayoutUsesWidgetRect);
        m_direction->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        // Its names follow the order: the newest first, or A to Z.
        const auto showDirection = [this] {
            const auto order = SessionOrder(m_order->currentData().toInt());
            const bool reversed = m_direction->count() > 0 ? m_direction->currentData().toBool()
                                                           : m_settings.reversed;
            const QSignalBlocker quiet(m_direction);
            m_direction->clear();
            for (const bool way : {false, true})
                m_direction->addItem(directionName(order, way), way);
            m_direction->setCurrentIndex(reversed ? 1 : 0);
            m_direction->setVisible(canReverse(order));
        };
        showDirection();
        connect(m_order, &QComboBox::currentIndexChanged, this, showDirection);
        auto *sorting = new QWidget(content);
        auto *sortRow = new QHBoxLayout(sorting);
        sortRow->setContentsMargins(0, 0, 0, 0);
        sortRow->addWidget(m_order);
        sortRow->addWidget(m_direction);
        sortRow->addStretch(1);
        sorting->setFocusProxy(m_order);
        form->addRow(tr("Sort by"), sorting);
        m_needsInputFirst = addSwitch(form, tr("Needs input first"), u"needsInputFirst"_s,
                                      m_settings.needsInputFirst);
        m_needsInputFirst->setToolTip(tr("Sessions that need input go before the others, and "
                                         "ended ones after them, whatever the list is sorted "
                                         "by."));
        const SymbolLook &inAll = m_collector.symbolLook();
        m_stateLook = addChoice(form, tr("State as"), u"stateLook"_s, tr("Label"),
                                tr("Coloured circle"), inAll.state, m_settings.symbols.state);
        m_statusLook = addChoice(form, tr("Status as"), u"statusLook"_s, tr("Label"),
                                 tr("Coloured square"), inAll.status, m_settings.symbols.status);
        m_titlePlace = addChoice(form, tr("Session titles"), u"titlePlace"_s,
                                 tr("Beside the status"), tr("On a line of its own"),
                                 m_collector.areTitlesBelow(), m_settings.titlesBelow);
        m_tasks =
            addSwitch(form, tr("Show the progress of sessions"), u"tasks"_s, m_settings.tasks);
        m_tasks->setToolTip(tr("How far a session is and the step it works on, from its list of "
                               "tasks or from /highraven-progress."));
        m_summaries = addSwitch(form, tr("Show summaries"), u"summaries"_s, m_settings.summaries);
        m_repositories = addSwitch(form, tr("Show repositories and branches"), u"repositories"_s,
                                   m_settings.repositories);
        m_pulls =
            addSwitch(form, tr("Show pull requests and checks"), u"pulls"_s, m_settings.pulls);
        m_pulls->setToolTip(tr("Without the repositories and branches, they are beside the "
                               "session's title."));
        m_context = addSwitch(form, tr("Show the context size"), u"context"_s, m_settings.context);
        m_times = addSwitch(form, tr("Show the working time and the last activity"), u"times"_s,
                            m_settings.times);
    } else {
        m_columns.clear();
        for (const GroupLevel level : m_offered) {
            m_columns.append(
                {level,
                 addSwitch(form,
                           level == GroupLevel::Account ? tr("Show the account")
                                                        : tr("Show the machine"),
                           toText(level) + "Column"_L1, m_filterSettings.columns.contains(level))});
        }
    }
    column->addWidget(form);
    column->addStretch(1);
}

// The backgrounds of the rows, and where the details show.
void PanelSettingsDialog::addColours()
{
    QVBoxLayout *column = addPage(u"coloursPage"_s, tr("Colours and details"));
    QWidget *content = column->parentWidget();
    auto *form = new CardForm(content);
    m_groupColouring = new QComboBox(content);
    m_groupColouring->setObjectName(u"groupColouring"_s);
    m_groupColouring->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    m_groupColouring->addItem(tr("No colour"), int(GroupColouring::None));
    m_groupColouring->addItem(tr("The same colour for all"), int(GroupColouring::One));
    m_groupColouring->addItem(tr("Another colour for each"), int(GroupColouring::Each));
    m_groupColouring->setCurrentIndex(m_groupColouring->findData(int(m_settings.groupColouring)));
    m_groupColouring->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_groupColouring->setToolTip(tr("A group can also have a colour of its own, from its menu. "
                                    "That one goes before what is chosen here."));
    m_groupColour = new ColourChooser(content);
    m_groupColour->setObjectName(u"groupColour"_s);
    m_groupColour->setColour(m_settings.groupColour);
    auto *colouring = new QWidget(content);
    auto *colouringColumn = new QVBoxLayout(colouring);
    colouringColumn->setContentsMargins(0, 0, 0, 0);
    colouringColumn->addWidget(m_groupColouring);
    colouringColumn->addWidget(m_groupColour);
    colouring->setFocusProxy(m_groupColouring);
    const auto showColour = [this] {
        const bool isOne = m_groupColouring->currentData().toInt() == int(GroupColouring::One);
        if (isOne && m_groupColour->colour().isEmpty())
            m_groupColour->setColour(QString::fromLatin1(kGroupPalette.front().colour));
        m_groupColour->setVisible(isOne);
    };
    showColour();
    connect(m_groupColouring, &QComboBox::currentIndexChanged, this, showColour);
    form->addRow(tr("Rows of groups"), colouring);
    m_highlightsLatest = addSwitch(form, tr("Highlight the session that was active last"),
                                   u"highlightsLatest"_s, m_settings.highlightsLatest);
    m_highlightsLatest->setToolTip(tr("In each group. A list sorted by last activity has no need "
                                      "for it, and never shows it."));
    m_stripes =
        addSwitch(form, tr("Stripes: shade every other row"), u"stripes"_s, m_settings.stripes);
    m_detailsBeside = addSwitch(form, tr("One click shows the details beside the list"),
                                u"detailsBeside"_s, m_settings.detailsBeside);
    m_detailsBeside->setToolTip(tr("They open at the right, inside of this panel. A double "
                                   "click opens them in a window of their own either way."));
    column->addWidget(form);
    column->addStretch(1);
}

QSpinBox *PanelSettingsDialog::addMinutes(int at, int most, const QString &name)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(0, most);
    box->setValue(at);
    box->setSuffix(tr(" min"));
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return box;
}

// What every text here says is what I see, and what I decide: never the name of a state.
void PanelSettingsDialog::addTime(const HoursCount &count)
{
    using namespace std::chrono;
    QVBoxLayout *column = addPage(u"timePage"_s, tr("Time"));
    QWidget *content = column->parentWidget();
    auto *form = new CardForm(content);
    const auto addChoice = [&](const QString &name, const QStringList &texts, int at) {
        auto *box = new QComboBox(content);
        box->setObjectName(name);
        box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
        box->addItems(texts);
        box->setCurrentIndex(at);
        box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        return box;
    };

    m_counts = addChoice(u"countedTime"_s, {tr("Working"), tr("Working and waiting for my answer")},
                         count.waiting ? 1 : 0);
    m_counts->setToolTip(tr("Waiting for my answer is the time that a session waited on a "
                            "question, a permission prompt or an error. A finished turn is idle "
                            "either way."));
    form->addRow(tr("Count"), m_counts);
    m_longestWait = addMinutes(int(duration_cast<minutes>(count.longestWait).count()), 24 * 60,
                               u"longestWait"_s);
    m_longestWait->setSpecialValueText(tr("No limit"));
    m_longestWait->setToolTip(tr("A wait for my answer counts for this long at most, so that a "
                                 "question left unanswered overnight does not add the night."));
    form->addRow(tr("Longest wait"), m_longestWait);
    const auto canWait = [this] { m_longestWait->setEnabled(m_counts->currentIndex() == 1); };
    connect(m_counts, &QComboBox::currentIndexChanged, this, canWait);
    canWait();
    m_background = addSwitch(form,
                             tr("Count the time while only its subagents or its own tasks "
                                "run as working"),
                             u"countBackground"_s, count.background);
    m_background->setToolTip(tr("Off, a session that mostly hands work to subagents and waits on "
                                "CI shows much less."));

    m_listed = addChoice(
        u"listedSessions"_s,
        {tr("Those that worked in it"), tr("Those whose summary changed, and those that worked")},
        count.list == HoursCount::List::Worked ? 0 : 1);
    form->addRow(tr("An hour lists"), m_listed);
    m_least = addMinutes(int(duration_cast<minutes>(count.least).count()), 60, u"leastTime"_s);
    m_least->setSuffix(tr(" min in the hour"));
    m_least->setToolTip(tr("A session that worked counts at least this long in an hour to be "
                           "listed in it."));
    form->addRow(tr("Least time"), m_least);
    column->addWidget(form);
    column->addStretch(1);
}

void PanelSettingsDialog::build(const std::optional<PanelLook> &look)
{
    setObjectName(u"panelSettingsDialog"_s);
    setWindowTitle(tr("Edit panel"));

    m_pages = new QTabWidget(this);
    m_pages->setObjectName(u"pages"_s);
    AppStyle::setFormTabs(m_pages, 16); // in line with the cards
    TabList::addTo(m_pages);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_clear = buttons->addButton(tr("Clear Filter"), QDialogButtonBox::ResetRole);
    m_clear->setObjectName(u"clearFilter"_s);
    connect(m_clear, &QPushButton::clicked, this, &PanelSettingsDialog::clearFilter);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    // Above the tabs, as it is no part of any one of them.
    if (look) {
        m_lookForm = new PanelLookForm(*look, this);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(16, 14, 16, 10);
        top->addWidget(m_lookForm);
        layout->addLayout(top);
    } else {
        layout->addSpacing(14);
    }
    layout->addWidget(m_pages, 1);
    layout->addWidget(new Hairline(this));
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(16, 12, 16, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);

    addPages();
    markFilters();
}

// Makes the window as high as its highest tab needs, where the screen has the room.
void PanelSettingsDialog::fit()
{
    constexpr int width = 600;
    // Without a text that wraps outside of the tabs there is no such height.
    const int all = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width)
                                                  : layout()->totalSizeHint().height();
    int highest = 0;
    for (int i = 0; i < m_pages->count(); ++i) {
        const auto *page = qobject_cast<QScrollArea *>(m_pages->widget(i));
        highest = std::max(highest, page->widget()->layout()->totalHeightForWidth(width));
    }
    const int height =
        all - m_pages->sizeHint().height() + m_pages->tabBar()->sizeHint().height() + highest;
    resize(width, std::min(height, screen()->availableGeometry().height() * 4 / 5));
}

void PanelSettingsDialog::clearFilter()
{
    m_stateFilter->clear();
    m_placeFilter->clear();
}

void PanelSettingsDialog::markFilters()
{
    // A filter in a tab that is not in front is easily forgotten.
    const auto mark = [this](int page, const FilterForm *filter) {
        const bool isSet = !filter->isEmpty();
        m_pages->setTabIcon(page, isSet ? icons::icon(icons::Icon::FilterOn) : QIcon());
        m_pages->setTabToolTip(page, isSet ? tr("Filters by something here") : QString());
    };
    mark(0, m_stateFilter);
    mark(1, m_placeFilter);
    m_clear->setEnabled(!filter().isEmpty());
}

std::optional<PanelLook> PanelSettingsDialog::look() const
{
    return m_lookForm ? std::optional(m_lookForm->look()) : std::nullopt;
}

SessionFilter PanelSettingsDialog::filter() const
{
    SessionFilter filter = m_stateFilter->filter();
    m_placeFilter->writeTo(filter);
    return filter;
}

FilterSettings PanelSettingsDialog::filterSettings() const
{
    FilterSettings settings = m_filterSettings;
    settings.filter = filter();
    settings.usesDashboardFilter = m_dashboardFilter->isChecked();
    settings.columns.clear();
    for (const auto &[level, box] : m_columns) {
        if (box->isChecked())
            settings.columns.append(level);
    }
    if (m_counts) {
        HoursCount &count = settings.count.emplace();
        count.waiting = m_counts->currentIndex() == 1;
        count.longestWait = std::chrono::minutes(m_longestWait->value());
        count.background = m_background->isChecked();
        count.list = m_listed->currentIndex() == 0 ? HoursCount::List::Worked
                                                   : HoursCount::List::SummaryOrWorked;
        count.least = std::chrono::minutes(m_least->value());
    }
    return settings;
}

SessionListSettings PanelSettingsDialog::settings() const
{
    SessionListSettings settings = m_settings;
    settings.filter = filter();
    settings.usesDashboardFilter = m_dashboardFilter->isChecked();
    if (m_group) {
        settings.group = m_group->group();
        settings.needsInputFirst = m_needsInputFirst->isChecked();
        settings.order = SessionOrder(m_order->currentData().toInt());
        settings.reversed = m_direction->currentData().toBool();
        settings.tasks = m_tasks->isChecked();
        settings.summaries = m_summaries->isChecked();
        settings.repositories = m_repositories->isChecked();
        settings.pulls = m_pulls->isChecked();
        settings.context = m_context->isChecked();
        settings.times = m_times->isChecked();
        const auto chosen = [](const QComboBox *box) {
            const QVariant choice = box->currentData();
            return choice.isValid() ? std::optional(choice.toBool()) : std::nullopt;
        };
        settings.symbols = {chosen(m_stateLook), chosen(m_statusLook)};
        settings.titlesBelow = chosen(m_titlePlace);
        settings.archived = m_archived->isChecked();
        settings.detailsBeside = m_detailsBeside->isChecked();
        settings.groupColouring = GroupColouring(m_groupColouring->currentData().toInt());
        settings.groupColour = settings.groupColouring == GroupColouring::One
                                   ? m_groupColour->colour()
                                   : m_settings.groupColour;
        settings.highlightsLatest = m_highlightsLatest->isChecked();
        settings.stripes = m_stripes->isChecked();
    }
    return settings;
}

} // namespace highraven
