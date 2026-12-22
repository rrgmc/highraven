#include "ui/sessions/PanelSettingsDialog.h"

#include "ui/rows/RowDrawing.h"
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
                                         const FilterSettings &saved,
                                         const QList<GroupLevel> &columns, QWidget *parent)
    : QDialog(parent),
      m_collector(collector),
      m_isList(false),
      m_filterSettings(settings),
      m_savedFilter(saved),
      m_offered(columns)
{
    build();
    showSettings();
    fit();
}

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionListSettings &settings,
                                         const SessionListSettings &saved, QWidget *parent)
    : QDialog(parent), m_collector(collector), m_isList(true), m_settings(settings), m_saved(saved)
{
    build();
    showSettings();
    fit();
}

void PanelSettingsDialog::goBack()
{
    m_settings = m_saved;
    m_filterSettings = m_savedFilter;
    showSettings();
}

QCheckBox *PanelSettingsDialog::addSwitch(CardForm *form, const QString &text, const QString &name,
                                          bool isOn)
{
    auto *box = new SwitchBox(text, form);
    box->setObjectName(name);
    box->setChecked(isOn);
    connect(box, &QCheckBox::toggled, this, &PanelSettingsDialog::updateSaved);
    form->addRow(box);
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
    connect(filter, &FilterForm::changed, this, &PanelSettingsDialog::updateSaved);
    column->addWidget(filter);
    return filter;
}

// Makes the tabs again: what is saved can have values that no session has any more.
void PanelSettingsDialog::showSettings()
{
    const int current = m_pages->currentIndex();
    while (m_pages->count() > 0)
        delete m_pages->widget(0);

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
    if (!m_isList && m_filterSettings.count)
        addTime(*m_filterSettings.count);
    m_pages->setCurrentIndex(std::max(0, current));
    updateSaved();
}

// What the lines say, and for a session list its groups and its order.
void PanelSettingsDialog::addView()
{
    QVBoxLayout *column = addPage(u"viewPage"_s, tr("View"));
    QWidget *content = column->parentWidget();
    auto *form = new CardForm(content);
    if (m_isList) {
        m_group = new GroupEditor(m_settings.group, content);
        connect(m_group, &GroupEditor::changed, this, &PanelSettingsDialog::updateSaved);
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
        connect(m_order, &QComboBox::currentIndexChanged, this, [this, showDirection] {
            showDirection();
            updateSaved();
        });
        connect(m_direction, &QComboBox::currentIndexChanged, this,
                &PanelSettingsDialog::updateSaved);
        auto *sorting = new QWidget(content);
        auto *sortRow = new QHBoxLayout(sorting);
        sortRow->setContentsMargins(0, 0, 0, 0);
        sortRow->addWidget(m_order);
        sortRow->addWidget(m_direction);
        sortRow->addStretch(1);
        sorting->setFocusProxy(m_order);
        form->addRow(tr("Sort by"), sorting);
        m_tasks =
            addSwitch(form, tr("Show the step a session works on"), u"tasks"_s, m_settings.tasks);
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

QSpinBox *PanelSettingsDialog::addMinutes(int at, int most, const QString &name)
{
    auto *box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(0, most);
    box->setValue(at);
    box->setSuffix(tr(" min"));
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(box, &QSpinBox::valueChanged, this, &PanelSettingsDialog::updateSaved);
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
        connect(box, &QComboBox::currentIndexChanged, this, &PanelSettingsDialog::updateSaved);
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

// What is around the tabs.
void PanelSettingsDialog::build()
{
    setObjectName(u"panelSettingsDialog"_s);
    setWindowTitle(m_isList ? tr("Filter and groups") : tr("Filter and view"));

    m_pages = new QTabWidget(this);
    m_pages->setObjectName(u"pages"_s);
    m_pages->setDocumentMode(true); // no frame, as the window has none either

    // Under the form: above it, it would move the values away from the mouse when it comes.
    m_unsaved = new QWidget(this);
    m_unsaved->setObjectName(u"notSaved"_s);
    auto *around = new QVBoxLayout(m_unsaved);
    around->setContentsMargins(16, 12, 16, 0);
    auto *card = new Card(m_unsaved);
    card->setTint(rowcolours::attention);
    around->addWidget(card);
    auto *unsaved = new QHBoxLayout(card);
    unsaved->setContentsMargins(14, 8, 8, 8);
    unsaved->setSpacing(12);
    auto *warning =
        new QLabel(tr("Not saved. OK keeps this until High Raven closes, Save for good."), card);
    warning->setWordWrap(true);
    unsaved->addWidget(warning, 1);
    auto *revert = new QPushButton(tr("Revert to Saved"), card);
    revert->setObjectName(u"revertToSaved"_s);
    revert->setAutoDefault(false);
    connect(revert, &QPushButton::clicked, this, [this] { goBack(); });
    unsaved->addWidget(revert);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_clear = buttons->addButton(tr("Clear Filter"), QDialogButtonBox::ResetRole);
    m_clear->setObjectName(u"clearFilter"_s);
    connect(m_clear, &QPushButton::clicked, this, &PanelSettingsDialog::clearFilter);
    m_save = buttons->addButton(tr("Save"), QDialogButtonBox::ActionRole);
    m_save->setObjectName(u"save"_s);
    connect(m_save, &QPushButton::clicked, this, [this] {
        m_isToSave = true;
        accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_pages, 1);
    layout->addWidget(new Hairline(this));
    layout->addWidget(m_unsaved);
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(16, 12, 16, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);
}

// Makes the window as high as its highest tab needs, where the screen has the room.
void PanelSettingsDialog::fit()
{
    constexpr int width = 600;
    // Only with the notice is there a text that wraps in it. Without one there is no such height.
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

void PanelSettingsDialog::updateSaved()
{
    if (!m_placeFilter)
        return; // they are being made
    // A filter in a tab that is not in front is easily forgotten.
    const auto mark = [this](int page, const FilterForm *filter) {
        const bool isSet = !filter->isEmpty();
        m_pages->setTabIcon(page, isSet ? icons::icon(icons::Icon::FilterOn) : QIcon());
        m_pages->setTabToolTip(page, isSet ? tr("Filters by something here") : QString());
    };
    mark(0, m_stateFilter);
    mark(1, m_placeFilter);
    m_clear->setEnabled(!filter().isEmpty());
    const bool isSaved =
        m_isList ? isSame(settings(), m_saved) : isSame(filterSettings(), m_savedFilter);
    m_save->setEnabled(!isSaved);
    m_unsaved->setVisible(!isSaved);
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
        settings.order = SessionOrder(m_order->currentData().toInt());
        settings.reversed = m_direction->currentData().toBool();
        settings.tasks = m_tasks->isChecked();
        settings.summaries = m_summaries->isChecked();
        settings.repositories = m_repositories->isChecked();
        settings.pulls = m_pulls->isChecked();
        settings.context = m_context->isChecked();
        settings.times = m_times->isChecked();
        settings.archived = m_archived->isChecked();
    }
    return settings;
}

} // namespace highraven
