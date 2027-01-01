#include "ui/sessions/PanelSettingsDialog.h"

#include "dialogs/ChoiceBar.h"
#include "mirante/dashboard/panels/PanelLookForm.h"
#include "mirante/look/AppStyle.h"
#include "mirante/look/Card.h"
#include "mirante/look/ColorChooser.h"
#include "mirante/look/SwitchBox.h"
#include "mirante/look/TabList.h"
#include "ui/data/CollectorData.h"
#include "ui/sessions/CountsPreview.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/sessions/LayoutPreview.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/sessions/ValueChip.h"
#include "ui/style/FlowLayout.h"
#include "ui/style/Icons.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPreviewHeight = 190;
constexpr int kLeastPreviewHeight = 140; // on a low screen, before the page scrolls

QString hint()
{
    return PanelSettingsDialog::tr("Click a value to show only its sessions. Click it again to "
                                   "leave them out.");
}

QString aboutDashboard()
{
    return PanelSettingsDialog::tr("Whether the dashboard's filter counts in this panel. Off, it "
                                   "also shows sessions that this filter leaves out.");
}

// As high as its content, so that what is under it stands right there, and lower with a scroll bar
// where the page has no room for both.
class ChoicesArea : public QScrollArea
{
public:
    explicit ChoicesArea(QWidget *parent) : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    }

    QSize sizeHint() const override
    {
        const QLayout *content = widget()->layout();
        const int wide = std::max(viewport()->width(), content->totalMinimumSize().width());
        const QSize hint = content->totalSizeHint();
        return {hint.width(),
                content->hasHeightForWidth() ? content->totalHeightForWidth(wide) : hint.height()};
    }
    QSize minimumSizeHint() const override { return {widget()->minimumSizeHint().width(), 60}; }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QScrollArea::resizeEvent(event);
        if (event->oldSize().width() != event->size().width())
            updateGeometry();
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == widget() && event->type() == QEvent::LayoutRequest)
            updateGeometry();
        return QScrollArea::eventFilter(watched, event);
    }
};

} // namespace

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const FilterSettings &settings,
                                         const QList<GroupLevel> &columns, QWidget *parent,
                                         const std::optional<mirante::PanelLook> &look,
                                         const FilterAround &around)
    : QDialog(parent),
      m_collector(collector),
      m_kind(Kind::Filter),
      m_ownFilter{settings.filter, settings.usesDashboardFilter},
      m_filterSettings(settings),
      m_offered(columns),
      m_around(new FilterAroundParts(around, m_ownFilter.usesDashboardFilter, hint(),
                                     aboutDashboard(), this))
{
    build(look);
    fit();
}

PanelSettingsDialog::PanelSettingsDialog(CollectorData &collector,
                                         const SessionListSettings &settings, QWidget *parent,
                                         const std::optional<mirante::PanelLook> &look,
                                         const FilterAround &around)
    : QDialog(parent),
      m_collector(collector),
      m_layouts(&collector.layouts()),
      m_kind(Kind::List),
      m_ownFilter{settings.filter, settings.usesDashboardFilter, settings.archived,
                  settings.onlyArchived},
      m_settings(settings),
      m_around(new FilterAroundParts(around, m_ownFilter.usesDashboardFilter, hint(),
                                     aboutDashboard(), this))
{
    build(look);
    fit();
}

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionCountsSettings &settings, QWidget *parent,
                                         const std::optional<mirante::PanelLook> &look,
                                         const FilterAround &around)
    : QDialog(parent),
      m_collector(collector),
      m_kind(Kind::Counts),
      m_ownFilter{settings.filter, settings.usesDashboardFilter, settings.archived,
                  settings.onlyArchived},
      m_countsSettings(settings),
      m_around(new FilterAroundParts(around, m_ownFilter.usesDashboardFilter, hint(),
                                     aboutDashboard(), this))
{
    build(look);
    fit();
}

QCheckBox *PanelSettingsDialog::addSwitch(mirante::CardForm *form, const QString &text,
                                          const QString &name, bool isOn)
{
    auto *box = new mirante::SwitchBox(text, form);
    box->setObjectName(name);
    box->setChecked(isOn);
    form->addRow(box);
    return box;
}

// How the sessions look: one of the layouts, which are the same for every list.
void PanelSettingsDialog::addLayout(mirante::CardForm *form, QWidget *page)
{
    auto *choice = new QWidget(form);
    m_layout = new QComboBox(choice);
    m_layout->setObjectName(u"layout"_s);
    m_layout->setAttribute(Qt::WA_LayoutUsesWidgetRect); // in line with the groups
    m_layout->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_layout->setToolTip(tr("How the sessions look in this list, and which parts they have. The "
                            "default is for every list that has chosen no other."));
    m_preview = new LayoutPreview(m_collector.looks(), m_layouts->set().rows(), page);
    connect(m_layout, &QComboBox::currentIndexChanged, this, &PanelSettingsDialog::showPreview);
    showLayouts(m_settings.layout);
    auto *edit = new QPushButton(tr("Edit..."), choice);
    edit->setObjectName(u"editLayout"_s);
    edit->setAutoDefault(false);
    edit->setToolTip(tr("Change this layout, in every list that uses it"));
    connect(edit, &QPushButton::clicked, this, [this] {
        const QString chosen = m_layout->currentData().toString();
        SessionLayoutsDialog::editOne(*m_layouts, m_collector.looks(),
                                      m_layouts->set().used(chosen).id, this);
        showLayouts(chosen);
    });
    auto *row = new QHBoxLayout(choice);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(m_layout);
    row->addWidget(edit);
    row->addStretch(1);
    choice->setFocusProxy(m_layout);
    form->addRow(tr("Layout"), choice);
}

void PanelSettingsDialog::showLayouts(const QString &chosen)
{
    const SessionLayoutSet &set = m_layouts->set();
    const QSignalBlocker quiet(m_layout);
    m_layout->clear();
    m_layout->addItem(tr("Default (%1)").arg(set.standard().name), QString());
    for (const SessionLayout &layout : set.layouts())
        m_layout->addItem(layout.name, layout.id);
    m_layout->setCurrentIndex(std::max(0, m_layout->findData(chosen)));
    showPreview(); // the same one can look another way now
}

void PanelSettingsDialog::showPreview()
{
    m_preview->setLook(m_layouts->set().used(m_layout->currentData().toString()).look);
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
    m_around->addTexts(column);
    auto *filter = new FilterForm(m_collector, m_ownFilter.filter, part, content);
    connect(filter, &FilterForm::changed, this, &PanelSettingsDialog::markFilters);
    column->addWidget(filter);
    m_around->addOwn(filter);
    return filter;
}

void PanelSettingsDialog::addPages()
{
    QVBoxLayout *column = addPage(u"statusPage"_s, tr("Status"));
    m_statusFilter = addFilter(column, FilterForm::Part::Status);
    if (m_kind != Kind::Filter)
        m_statusFilter->offerArchived(!m_ownFilter.archived      ? ValueChip::Choice::Not
                                      : m_ownFilter.onlyArchived ? ValueChip::Choice::Only
                                                                 : ValueChip::Choice::Any);
    column->addStretch(1);

    column = addPage(u"placePage"_s, tr("Project and machine"));
    m_placeFilter = addFilter(column, FilterForm::Part::Place);
    column->addStretch(1);

    if (m_kind != Kind::Filter || !m_offered.isEmpty())
        addView();
    if (m_kind == Kind::List)
        addColors();
    if (m_filterSettings.count)
        addTime(*m_filterSettings.count);
}

// The order, and what it needs beside it: its direction, or what decides between those that are
// alike in an order of one way, and for the status where the finished ones go.
void PanelSettingsDialog::addSorting(mirante::CardForm *form)
{
    auto *sorting = new QWidget(form);
    auto *flow = new FlowLayout(sorting, 6); // as the groups above it
    const auto addBox = [sorting, flow](const QString &name) {
        auto *box = new QComboBox(sorting);
        box->setObjectName(name);
        box->setAttribute(Qt::WA_LayoutUsesWidgetRect);        // in line with the groups
        box->setSizeAdjustPolicy(QComboBox::AdjustToContents); // "Z to A" becomes "Newest first"
        flow->addWidget(box);
        return box;
    };
    m_order = addBox(u"order"_s);
    for (const SessionOrder order : kSessionOrders)
        m_order->addItem(nameOf(order), int(order));
    m_order->setCurrentIndex(m_order->findData(int(m_settings.order)));
    m_direction = addBox(u"direction"_s);
    m_direction->setAccessibleName(tr("Direction"));
    m_thenBy = addBox(u"thenBy"_s);
    m_thenBy->setAccessibleName(tr("Then by"));
    m_thenBy->setToolTip(tr("What decides between sessions that the first order finds alike."));
    for (const SessionOrder order : kSecondOrders)
        m_thenBy->addItem(tr("then %1").arg(nameOf(order)), int(order));
    m_thenBy->setCurrentIndex(m_thenBy->findData(int(m_settings.thenBy)));
    m_thenDirection = addBox(u"thenDirection"_s);
    m_thenDirection->setAccessibleName(tr("Direction of the second order"));
    m_finished = addBox(u"finished"_s);
    m_finished->setAccessibleName(tr("Finished sessions"));
    m_finished->setToolTip(tr("Where the sessions go that are merged, idle or ended."));
    for (const FinishedPlace place : kFinishedPlaces)
        m_finished->addItem(nameOf(place), int(place));
    m_finished->setCurrentIndex(m_finished->findData(int(m_settings.finished)));
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    sorting->setSizePolicy(policy);
    sorting->setFocusProxy(m_order);

    // The names of a direction follow its order: the newest first, or A to Z.
    const auto showDirection = [](QComboBox *box, SessionOrder order, bool stored) {
        const bool reversed = box->count() > 0 ? box->currentData().toBool() : stored;
        const QSignalBlocker quiet(box);
        box->clear();
        for (const bool way : {false, true})
            box->addItem(directionName(order, way), way);
        box->setCurrentIndex(reversed ? 1 : 0);
    };
    const auto showSorting = [this, showDirection] {
        const auto order = SessionOrder(m_order->currentData().toInt());
        showDirection(m_direction, order, m_settings.reversed);
        showDirection(m_thenDirection, SessionOrder(m_thenBy->currentData().toInt()),
                      m_settings.thenReversed);
        m_direction->setVisible(canReverse(order));
        m_thenBy->setVisible(!canReverse(order));
        m_thenDirection->setVisible(!canReverse(order));
        m_finished->setVisible(order == SessionOrder::Status);
    };
    showSorting();
    connect(m_order, &QComboBox::currentIndexChanged, this, showSorting);
    connect(m_thenBy, &QComboBox::currentIndexChanged, this, showSorting);
    form->addRow(tr("Sort by"), sorting);
}

// The groups of a session list and its order.
void PanelSettingsDialog::addListView(mirante::CardForm *form)
{
    QWidget *content = form->parentWidget();
    m_group = new GroupEditor(m_settings.group, content);
    form->addRow(tr("Group by"), m_group);
    m_groupView = new ChoiceBar(content);
    m_groupView->setObjectName(u"groupView"_s);
    for (const GroupView view : kGroupViews)
        m_groupView->addChoice(nameOf(view), int(view));
    m_groupView->setCurrent(int(m_settings.groupView));
    m_groupView->setToolTip(tr("Each group of the first level can be a column or a tab. The "
                               "other levels are headings in it."));
    const auto canChooseView = [this] { m_groupView->setEnabled(!m_group->group().isEmpty()); };
    connect(m_group, &GroupEditor::changed, this, canChooseView);
    canChooseView();
    form->addRow(tr("Show groups"), m_groupView);
    m_groupIcons =
        addSwitch(form, tr("Show the icons of the groups"), u"groupIcons"_s, m_settings.groupIcons);
    m_groupIcons->setToolTip(tr("A project, a machine, an account or an agent has the icon of "
                                "its pill beside its name. Customize Pills... changes it."));
    addSorting(form);
    m_needsInputFirst =
        addSwitch(form, tr("Needs input first"), u"needsInputFirst"_s, m_settings.needsInputFirst);
    m_needsInputFirst->setToolTip(tr("Sessions that need input go before the others, and "
                                     "ended ones after them, whatever the list is sorted "
                                     "by."));
    m_favoritesFirst =
        addSwitch(form, tr("Favorites first"), u"favoritesFirst"_s, m_settings.favoritesFirst);
    m_favoritesFirst->setToolTip(tr("Sessions marked as Favorite go before the others, "
                                    "whatever the list is sorted by. With \"Needs input "
                                    "first\", they go after those that need input."));
    m_heldLast = addSwitch(form, tr("Muted and on hold last"), u"heldLast"_s, m_settings.heldLast);
    m_heldLast->setToolTip(tr("Sessions whose attention is On Hold or Muted go after all others, "
                              "also after ended ones, whatever the list is sorted by. One on hold "
                              "goes back to its usual place when it asks something new."));
}

void PanelSettingsDialog::addCountsView(mirante::CardForm *form, QWidget *page)
{
    m_group = new GroupEditor(m_countsSettings.group, form->parentWidget());
    m_group->setToolTip(tr("The last one becomes the boxes, and the others their headings."));
    form->addRow(tr("Group by"), m_group);
    m_countsView = new QComboBox(form->parentWidget());
    m_countsView->setObjectName(u"countsView"_s);
    m_countsView->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    for (const CountsView view : kCountsViews)
        m_countsView->addItem(nameOf(view), int(view));
    m_countsView->setCurrentIndex(m_countsView->findData(int(m_countsSettings.view)));
    m_countsView->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form->addRow(tr("Show as"), m_countsView);
    m_centered = addSwitch(form, tr("Center the text in the boxes"), u"centered"_s,
                           m_countsSettings.centered);
    m_centered->setToolTip(tr("Off, it is at the left. The numbers of a table are always "
                              "centered."));
    m_groupIcons = addSwitch(form, tr("Show the icons of the groups"), u"groupIcons"_s,
                             m_countsSettings.groupIcons);
    m_groupIcons->setToolTip(tr("Before the name of a group, the icon that you chose for its pill "
                                "with Customize Pills..., or the logo of an agent. A group "
                                "without one has only its name."));
    m_countsPreview = new CountsPreview(m_collector, page);
    connect(m_group, &GroupEditor::changed, this, &PanelSettingsDialog::showCountsPreview);
    connect(m_countsView, &QComboBox::currentIndexChanged, this,
            &PanelSettingsDialog::showCountsPreview);
    connect(m_centered, &QCheckBox::toggled, this, &PanelSettingsDialog::showCountsPreview);
    connect(m_groupIcons, &QCheckBox::toggled, this, &PanelSettingsDialog::showCountsPreview);
    showCountsPreview();
}

void PanelSettingsDialog::showCountsPreview()
{
    SessionCountsSettings shown;
    takeCountsViewInto(shown);
    m_countsPreview->showCounts(shown);
}

void PanelSettingsDialog::takeCountsViewInto(SessionCountsSettings &settings) const
{
    settings.group = m_group->group();
    settings.view = CountsView(m_countsView->currentData().toInt());
    settings.centered = m_centered->isChecked();
    settings.groupIcons = m_groupIcons->isChecked();
}

// What the lines say, or how the groups show.
void PanelSettingsDialog::addView()
{
    if (m_kind != Kind::Filter) {
        addViewWithPreview();
        return;
    }
    QVBoxLayout *column = addPage(u"viewPage"_s, tr("View"));
    auto *form = new mirante::CardForm(column->parentWidget());
    m_columns.clear();
    for (const GroupLevel level : m_offered) {
        m_columns.append({level, addSwitch(form,
                                           level == GroupLevel::Account ? tr("Show the account")
                                                                        : tr("Show the machine"),
                                           toText(level) + "Column"_L1,
                                           m_filterSettings.columns.contains(level))});
    }
    column->addWidget(form);
    column->addStretch(1);
}

// Under many choices, the preview was easily missed.
void PanelSettingsDialog::addViewWithPreview()
{
    auto *page = new QWidget(m_pages);
    page->setObjectName(u"viewPage"_s);
    auto *content = new QWidget;
    auto *form = new mirante::CardForm(content);
    auto *choices = new QVBoxLayout(content);
    choices->setContentsMargins(16, 14, 16, 4);
    choices->addWidget(form);
    m_viewFoot = new QWidget(page);
    auto *foot = new QVBoxLayout(m_viewFoot);
    foot->setContentsMargins(16, 8, 16, 16);
    foot->setSpacing(8);
    if (m_kind == Kind::List) {
        addListView(form);
        // The only choice that the preview goes by.
        auto *layoutForm = new mirante::CardForm(m_viewFoot);
        addLayout(layoutForm, m_viewFoot);
        foot->addWidget(layoutForm);
    } else {
        addCountsView(form, m_viewFoot);
    }
    QWidget *preview = m_preview;
    if (m_countsPreview)
        preview = m_countsPreview;
    preview->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
    // It asks for no more than this, and takes what is left over. fit() gives it more.
    auto *row = new QHBoxLayout;
    row->addStrut(kLeastPreviewHeight);
    row->addWidget(preview);
    foot->addLayout(row, 1);

    m_viewChoices = new ChoicesArea(page);
    m_viewChoices->setObjectName(u"viewChoices"_s);
    m_viewChoices->setWidget(content);
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(m_viewChoices);
    // Where the choices go on under the edge.
    auto *edge = new mirante::Hairline(page);
    QSizePolicy keepsPlace = edge->sizePolicy();
    keepsPlace.setRetainSizeWhenHidden(true);
    edge->setSizePolicy(keepsPlace);
    edge->hide();
    connect(m_viewChoices->verticalScrollBar(), &QScrollBar::rangeChanged, edge,
            [edge](int, int most) { edge->setVisible(most > 0); });
    column->addWidget(edge);
    column->addWidget(m_viewFoot, 1);
    m_pages->addTab(page, tr("View"));
}

// The backgrounds of the rows.
void PanelSettingsDialog::addColors()
{
    QVBoxLayout *column = addPage(u"colorsPage"_s, tr("Colors"));
    QWidget *content = column->parentWidget();
    auto *form = new mirante::CardForm(content);
    m_groupColoring = new QComboBox(content);
    m_groupColoring->setObjectName(u"groupColoring"_s);
    m_groupColoring->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    m_groupColoring->addItem(tr("No color"), int(GroupColoring::None));
    m_groupColoring->addItem(tr("The same color for all"), int(GroupColoring::One));
    m_groupColoring->addItem(tr("Another color for each"), int(GroupColoring::Each));
    m_groupColoring->setCurrentIndex(m_groupColoring->findData(int(m_settings.groupColoring)));
    m_groupColoring->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_groupColoring->setToolTip(tr("A group can also have a color of its own, from its menu. "
                                   "That one goes before what is chosen here."));
    m_groupColor = new mirante::ColorChooser(content);
    m_groupColor->setObjectName(u"groupColor"_s);
    m_groupColor->setColor(m_settings.groupColor);
    auto *coloring = new QWidget(content);
    auto *coloringColumn = new QVBoxLayout(coloring);
    coloringColumn->setContentsMargins(0, 0, 0, 0);
    coloringColumn->addWidget(m_groupColoring);
    coloringColumn->addWidget(m_groupColor);
    coloring->setFocusProxy(m_groupColoring);
    const auto showColor = [this] {
        const bool isOne = m_groupColoring->currentData().toInt() == int(GroupColoring::One);
        if (isOne && m_groupColor->color().isEmpty())
            m_groupColor->setColor(QString::fromLatin1(kGroupPalette.front().color));
        m_groupColor->setVisible(isOne);
    };
    showColor();
    connect(m_groupColoring, &QComboBox::currentIndexChanged, this, showColor);
    form->addRow(tr("Rows of groups"), coloring);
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
    auto *form = new mirante::CardForm(content);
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

void PanelSettingsDialog::build(const std::optional<mirante::PanelLook> &look)
{
    setObjectName(u"panelSettingsDialog"_s);
    setWindowTitle(tr("Edit panel"));

    m_pages = new QTabWidget(this);
    m_pages->setObjectName(u"pages"_s);
    mirante::AppStyle::setFormTabs(m_pages, 16); // in line with the cards
    mirante::TabList::addTo(m_pages);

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
        m_lookForm = new mirante::PanelLookForm(*look, this);
        m_around->addChoice(m_lookForm);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(16, 14, 16, 10);
        top->addWidget(m_lookForm);
        layout->addLayout(top);
    } else {
        layout->addSpacing(14);
    }
    layout->addWidget(m_pages, 1);
    layout->addWidget(new mirante::Hairline(this));
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(16, 12, 16, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);

    addPages();
    markFilters();
    connect(m_around, &FilterAroundParts::changed, this, &PanelSettingsDialog::markFilters);
}

// Makes the window as high as its highest tab needs, where the screen has the room.
void PanelSettingsDialog::fit()
{
    // The preview has room for the wide form of a list.
    const int width = m_preview ? 700 : 600;
    // Without a text that wraps outside of the tabs there is no such height.
    const int all = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width)
                                                  : layout()->totalSizeHint().height();
    int highest = 0;
    for (int i = 0; i < m_pages->count(); ++i) {
        const auto heightOf = [width](const QWidget *part) {
            const QLayout *content = part->layout();
            return content->hasHeightForWidth() ? content->totalHeightForWidth(width)
                                                : content->totalSizeHint().height();
        };
        const auto *page = qobject_cast<QScrollArea *>(m_pages->widget(i));
        const int wanted = page ? heightOf(page->widget())
                                : heightOf(m_viewChoices->widget()) + heightOf(m_viewFoot) +
                                      kPreviewHeight - kLeastPreviewHeight;
        highest = std::max(highest, wanted);
    }
    const int height =
        all - m_pages->sizeHint().height() + m_pages->tabBar()->sizeHint().height() + highest;
    resize(width, std::min(height, screen()->availableGeometry().height() * 4 / 5));
}

void PanelSettingsDialog::clearFilter()
{
    m_statusFilter->clear();
    m_placeFilter->clear();
}

void PanelSettingsDialog::markFilters()
{
    // A filter in a tab that is not in front is easily forgotten.
    const auto mark = [this](int page, const FilterForm *filter) {
        const bool isSet = m_around->isOwn() && !filter->isEmpty();
        m_pages->setTabIcon(page, isSet ? icons::icon(icons::Icon::FilterOn) : QIcon());
        m_pages->setTabToolTip(page, isSet ? tr("Filters by something here") : QString());
    };
    mark(0, m_statusFilter);
    mark(1, m_placeFilter);
    m_clear->setEnabled(m_around->isOwn() && (!filter().isEmpty() || m_statusFilter->archived() ==
                                                                         ValueChip::Choice::Only));
}

std::optional<mirante::PanelLook> PanelSettingsDialog::look() const
{
    return m_lookForm ? std::optional(m_lookForm->look()) : std::nullopt;
}

SessionFilter PanelSettingsDialog::filter() const
{
    SessionFilter filter = m_statusFilter->filter();
    m_placeFilter->writeTo(filter);
    return filter;
}

template <typename Settings>
void PanelSettingsDialog::takeFilterInto(Settings &settings) const
{
    settings.filter = filter();
    settings.usesDashboardFilter = m_around->usesDashboard();
    settings.filterFrom = m_around->chosen();
    if constexpr (requires { settings.archived; }) {
        settings.archived = m_statusFilter->archived() != ValueChip::Choice::Not;
        settings.onlyArchived = m_statusFilter->archived() == ValueChip::Choice::Only;
    }
}

SessionCountsSettings PanelSettingsDialog::countsSettings() const
{
    SessionCountsSettings settings = m_countsSettings;
    takeFilterInto(settings);
    if (m_countsView)
        takeCountsViewInto(settings);
    return settings;
}

FilterSettings PanelSettingsDialog::filterSettings() const
{
    FilterSettings settings = m_filterSettings;
    takeFilterInto(settings);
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
    takeFilterInto(settings);
    if (m_groupView) {
        settings.group = m_group->group();
        settings.groupView = GroupView(m_groupView->current());
        settings.groupIcons = m_groupIcons->isChecked();
        settings.needsInputFirst = m_needsInputFirst->isChecked();
        settings.favoritesFirst = m_favoritesFirst->isChecked();
        settings.heldLast = m_heldLast->isChecked();
        settings.order = SessionOrder(m_order->currentData().toInt());
        settings.reversed = m_direction->currentData().toBool();
        settings.thenBy = SessionOrder(m_thenBy->currentData().toInt());
        settings.thenReversed = m_thenDirection->currentData().toBool();
        settings.finished = FinishedPlace(m_finished->currentData().toInt());
        settings.layout = m_layout->currentData().toString();
        settings.groupColoring = GroupColoring(m_groupColoring->currentData().toInt());
        settings.groupColor = settings.groupColoring == GroupColoring::One ? m_groupColor->color()
                                                                           : m_settings.groupColor;
    }
    return settings;
}

} // namespace highraven
