#include "ui/AppToolBar.h"

#include "mirante/dashboard/DashboardDisplay.h"
#include "mirante/look/AppStyle.h"
#include "mirante/look/FrameColor.h"
#include "ui/CollectorCommands.h"
#include "ui/UsagePopup.h"
#include "ui/data/CollectorData.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/style/Icons.h"

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QLayout>
#include <QLineEdit>
#include <QMainWindow>
#include <QSignalBlocker>
#include <QStyleOptionToolButton>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <span>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A pause in typing, before the lists are filtered: each search goes over every session.
constexpr int kTypingMs = 150;
constexpr int kFieldWidth = 280;
constexpr int kNarrowField = 150; // when the window has no room for more

class SearchField : public QLineEdit
{
public:
    using QLineEdit::QLineEdit;
    QSize sizeHint() const override { return {kFieldWidth, QLineEdit::sizeHint().height()}; }
    QSize minimumSizeHint() const override
    {
        return {kNarrowField, QLineEdit::minimumSizeHint().height()};
    }
};

int commandWidth(const QToolButton &button, bool hasName)
{
    QStyleOptionToolButton option;
    option.initFrom(&button);
    option.features = QStyleOptionToolButton::None;
    option.subControls = QStyle::SC_ToolButton;
    return mirante::AppStyle::toolButtonWidth(button, option, hasName);
}

} // namespace

AppToolBar::AppToolBar(CollectorData &data, const mirante::PanelRegistry &registry,
                       mirante::DashboardDisplay &display, QMainWindow *window, ToolBarLook look)
    : QToolBar(tr("Toolbar"), window),
      m_data(data),
      m_registry(registry),
      m_display(display),
      m_look(look),
      m_typing(new QTimer(this))
{
    setObjectName(u"appToolBar"_s);
    setMovable(false);
    setFloatable(false);
    toggleViewAction()->setVisible(false); // View > Toolbar has it, for every window at once
    setIconSize(QSize(16, 16));
    // On macOS the toolbar is the title bar's, where the icons of commands go alone (the Qt 6
    // guide, "macOS look"). Elsewhere the names say what a new icon does.
    setToolButtonStyle(look == ToolBarLook::IconsOnly ? Qt::ToolButtonIconOnly
                                                      : Qt::ToolButtonTextBesideIcon);

    // Off the edges of the window, as the panels are. The spacing of the items adds to it.
    const auto addMargin = [this, look] {
        auto *margin = new QWidget(this);
        margin->setFixedWidth(look == ToolBarLook::IconsOnly ? 4 : 1);
        addWidget(margin);
    };
    if (look == ToolBarLook::Names)
        addMargin();

    QAction *pause = command(CollectorCommands::pauseText(data.isPaused()), u"toolbarPause"_s,
                             icons::Icon::Pause);
    const auto showPause = [this, pause] {
        const bool paused = m_data.isPaused();
        pause->setText(CollectorCommands::pauseText(paused));
        pause->setIcon(icons::icon(paused ? icons::Icon::Resume : icons::Icon::Pause));
    };
    showPause();
    connect(pause, &QAction::triggered, this, [this] { m_data.setPaused(!m_data.isPaused()); });
    connect(&data, &CollectorData::stateChanged, pause, showPause);

    m_accounts = command(tr("Accounts..."), u"toolbarAccounts"_s, icons::Icon::Account);
    connect(m_accounts, &QAction::triggered, this,
            [this] { SessionCommands::manageAccounts(m_data, this->window()); });

    QAction *layouts =
        command(tr("Session Layouts"), u"toolbarSessionLayouts"_s, icons::Icon::SessionLayout);
    connect(layouts, &QAction::triggered, this, [this] {
        SessionLayoutsDialog::edit(m_data.layouts(), m_data.looks(),
                                   m_data.layouts().set().standard().id, this->window());
    });

    m_pills = command(tr("Customize Pills..."), u"toolbarCustomizePills"_s, icons::Icon::Pills);
    const auto showPills = [this] { m_pills->setEnabled(m_data.hasLooks()); };
    showPills();
    connect(m_pills, &QAction::triggered, this,
            [this] { SessionCommands::customizePills(m_data, this->window()); });
    connect(&data, &CollectorData::looksChanged, m_pills, showPills);

    m_switches = addSeparator();
    // Only here, in no menu: its list opens under the button.
    if (UsagePopup::isPossible(registry)) {
        m_usageAction = command(tr("Usage"), u"toolbarUsage"_s, icons::Icon::Usage);
        connect(m_usageAction, &QAction::triggered, this, &AppToolBar::showUsage);
    }
    m_foldBranches = command(tr("Fold Branches"), u"toolbarFoldBranches"_s, icons::Icon::Branch);
    m_foldBranches->setCheckable(true);
    const auto showFoldBranches = [this] { m_foldBranches->setChecked(m_data.foldsBranches()); };
    showFoldBranches();
    connect(m_foldBranches, &QAction::triggered, this,
            [this](bool on) { m_data.setFoldsBranches(on); });
    connect(&data, &CollectorData::foldsBranchesChanged, m_foldBranches, showFoldBranches);

    m_foldSummaries =
        command(tr("Fold Summaries"), u"toolbarFoldSummaries"_s, icons::Icon::Summary);
    m_foldSummaries->setCheckable(true);
    const auto showFoldSummaries = [this] { m_foldSummaries->setChecked(m_data.foldsSummaries()); };
    showFoldSummaries();
    connect(m_foldSummaries, &QAction::triggered, this,
            [this](bool on) { m_data.setFoldsSummaries(on); });
    connect(&data, &CollectorData::foldsSummariesChanged, m_foldSummaries, showFoldSummaries);

    m_hideTitleBars =
        command(tr("Hide Title Bars"), u"toolbarHideTitleBars"_s, icons::Icon::TitleBar);
    m_hideTitleBars->setCheckable(true);
    const auto showHideTitleBars = [this] {
        m_hideTitleBars->setChecked(m_display.hidesTitleBars());
    };
    showHideTitleBars();
    connect(m_hideTitleBars, &QAction::triggered, this,
            [this](bool on) { m_display.setHidesTitleBars(on); });
    connect(&display, &mirante::DashboardDisplay::hidesTitleBarsChanged, m_hideTitleBars,
            showHideTitleBars);

    m_end = addSeparator();
    m_filters = new QuickFilters(data, look, this);
    addWidget(m_filters);

    // The search, at the end of the row.
    auto *end = new QWidget(this);
    end->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    addWidget(end);
    m_field = new SearchField(this);
    m_field->setObjectName(u"search"_s);
    m_field->setPlaceholderText(tr("Search sessions, or #123"));
    m_field->setToolTip(tr("Shows in every session list only the sessions with these words: in "
                           "the title, project, machine, account, category, status, summary, "
                           "repository, branch or pull request. #123 finds a pull or merge "
                           "request by its number."));
    m_field->setAccessibleName(tr("Search sessions"));
    m_field->setClearButtonEnabled(true);
    m_searchIcon = m_field->addAction(icons::icon(icons::Icon::Search), QLineEdit::LeadingPosition);
    m_field->setMaximumWidth(kFieldWidth);
    m_field->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    m_field->setText(data.search().text());
    addWidget(m_field);
    addMargin();

    // Escape empties the field, and a second one gives the keys back to the lists.
    auto *clear = new QAction(m_field);
    clear->setShortcut(Qt::Key_Escape);
    clear->setShortcutContext(Qt::WidgetShortcut);
    connect(clear, &QAction::triggered, this, [this] {
        if (m_field->text().isEmpty()) {
            if (auto *window = qobject_cast<QMainWindow *>(this->window());
                window && window->centralWidget())
                window->centralWidget()->setFocus(Qt::ShortcutFocusReason);
            return;
        }
        m_field->clear();
        search();
    });
    m_field->addAction(clear);

    m_typing->setSingleShot(true);
    m_typing->setInterval(kTypingMs);
    connect(m_typing, &QTimer::timeout, this, &AppToolBar::search);
    connect(m_field, &QLineEdit::textEdited, m_typing, qOverload<>(&QTimer::start));
    connect(m_field, &QLineEdit::returnPressed, this, &AppToolBar::search);
    // What another window's field asks for.
    connect(&data, &CollectorData::searchChanged, this, [this] {
        if (m_field->text().trimmed() == m_data.search().text())
            return;
        m_typing->stop();
        const QSignalBlocker quiet(m_field);
        m_field->setText(m_data.search().text());
    });

    m_find = new QAction(tr("Search Sessions"), this);
    m_find->setObjectName(u"searchSessions"_s);
    m_find->setShortcut(QKeySequence::Find);
    connect(m_find, &QAction::triggered, this, &AppToolBar::showSearch);
    window->addAction(m_find); // its key works with the menus hidden too
}

void AppToolBar::addCommand(QAction *action)
{
    insert(m_switches, action);
}

void AppToolBar::addSwitch(QAction *action)
{
    insert(m_end, action);
}

void AppToolBar::insert(QAction *before, QAction *action)
{
    insertAction(before, action); // at the end while there is none
    if (m_look == ToolBarLook::IconsOnly)
        return; // the title bar's buttons are the system's
    if (auto *button = qobject_cast<QToolButton *>(widgetForAction(action)))
        mirante::AppStyle::setRaised(button);
}

QSize AppToolBar::sizeHint() const
{
    QSize size = QToolBar::sizeHint();
    size.setWidth(widthWith(m_look == ToolBarLook::Names, QuickFilters::Names::All) + kFieldWidth);
    return size;
}

bool AppToolBar::event(QEvent *event)
{
    const bool isDone = QToolBar::event(event);
    // The layout asks for another pass when a text, a font or what is visible changes.
    if (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest ||
        event->type() == QEvent::Show)
        fit();
    return isDone;
}

int AppToolBar::widthWith(bool hasCommandNames, QuickFilters::Names names) const
{
    const QMargins margins = layout()->contentsMargins();
    const int spacing = layout()->spacing();
    int width = margins.left() + margins.right() - spacing; // the first item has none before it
    for (QAction *action : actions()) {
        const QWidget *widget = widgetForAction(action);
        if (!action->isVisible() || !widget)
            continue;
        width += spacing;
        if (widget == m_field)
            continue;
        if (widget == m_filters)
            width += m_filters->widthWith(names);
        else if (const auto *button = qobject_cast<const QToolButton *>(widget);
                 button && m_look == ToolBarLook::Names)
            width += commandWidth(*button, hasCommandNames);
        else
            width += std::max({0, widget->minimumWidth(), widget->sizeHint().width()});
    }
    return width;
}

// The layout hides what has no room for its least width, and a hidden search loses the cursor. So
// that width is always the smallest, and the widths wanted here never add up to more than there is.
// What is shown follows only from the width of the row and of the texts, never from what was shown
// before, so that the pass that this asks for changes nothing more.
void AppToolBar::fit()
{
    using Names = QuickFilters::Names;
    if (!m_field)
        return;
    struct Step {
        bool hasCommandNames;
        Names filters;
        int field; // the least that the search takes
    };
    constexpr Step kSteps[] = {{true, Names::All, kFieldWidth},
                               {true, Names::Chosen, kNarrowField},
                               {true, Names::None, kNarrowField},
                               {false, Names::Chosen, kNarrowField},
                               {false, Names::None, kNarrowField}};
    const auto roomForField = [this](const Step &step) {
        return width() - widthWith(step.hasCommandNames, step.filters);
    };
    constexpr Step kIconSteps[] = {{false, Names::All, kFieldWidth},
                                   {false, Names::Chosen, kNarrowField},
                                   {false, Names::None, kNarrowField}};
    const bool canNameCommands = m_look == ToolBarLook::Names;
    const std::span<const Step> steps =
        canNameCommands ? std::span<const Step>(kSteps) : std::span<const Step>(kIconSteps);
    auto step = std::ranges::find_if(
        steps, [&](const Step &each) { return roomForField(each) >= each.field; });
    if (step == steps.end())
        --step;

    if (canNameCommands) {
        for (QAction *action : actions()) {
            if (auto *button = qobject_cast<QToolButton *>(widgetForAction(action)))
                button->setMinimumWidth(commandWidth(*button, false));
        }
        setToolButtonStyle(step->hasCommandNames ? Qt::ToolButtonTextBesideIcon
                                                 : Qt::ToolButtonIconOnly);
    }
    m_filters->setMaximumWidth(m_filters->widthWith(step->filters));
    m_field->setMaximumWidth(std::clamp(roomForField(*step), kNarrowField, kFieldWidth));
    layout()->activate(); // now, so that nothing is painted in between
}

// Without a tooltip of its own, a button has its name as the tooltip.
QAction *AppToolBar::command(const QString &text, const QString &name, icons::Icon icon)
{
    auto *action = new QAction(icons::icon(icon), text, this);
    action->setObjectName(name);
    action->setMenuRole(QAction::NoRole);
    action->setIconVisibleInMenu(false);
    insert(nullptr, action);
    return action;
}

// The field draws its icon without the style, so AppStyle does not see it.
void AppToolBar::setFieldColor(const QColor &color)
{
    const QIcon icon = icons::icon(icons::Icon::Search);
    if (!color.isValid()) {
        m_field->setPalette(QPalette());
        m_searchIcon->setIcon(icon);
        return;
    }
    QPalette palette = mirante::framecolor::palette(QApplication::palette(), color);
    palette.setColor(QPalette::Base, color);
    m_field->setPalette(palette);
    m_searchIcon->setIcon(
        mirante::framecolor::readableIcon(icon, QSize(16, 16), devicePixelRatioF(), palette));
}

void AppToolBar::showUsage()
{
    if (!m_usage)
        m_usage = new UsagePopup(m_registry, widgetForAction(m_usageAction));
    m_usage->open();
}

// With its window, such as when that goes to the tray.
void AppToolBar::hideEvent(QHideEvent *event)
{
    if (m_usage)
        m_usage->close();
    QToolBar::hideEvent(event);
}

void AppToolBar::search()
{
    m_typing->stop();
    m_data.setSearch(m_field->text());
}

void AppToolBar::showSearch()
{
    if (isHidden())
        emit showRequested();
    m_field->setFocus(Qt::ShortcutFocusReason);
    m_field->selectAll();
}

} // namespace highraven
