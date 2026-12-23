#include "ui/AppToolBar.h"

#include "ui/CollectorCommands.h"
#include "ui/data/CollectorData.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/style/AppStyle.h"
#include "ui/style/Icons.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMainWindow>
#include <QPointer>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>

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

} // namespace

AppToolBar::AppToolBar(CollectorData &data, QMainWindow *window, ToolBarLook look)
    : QToolBar(tr("Toolbar"), window), m_data(data), m_look(look), m_typing(new QTimer(this))
{
    setObjectName(u"appToolBar"_s);
    setMovable(false);
    setFloatable(false);
    toggleViewAction()->setVisible(false); // View > Toolbar has it, for every window at once
    setIconSize(QSize(16, 16));
    // On macOS the toolbar is the title bar's, where icons go alone (the Qt 6 guide, "macOS
    // look"). Elsewhere the names say what a new icon does.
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

    QAction *accounts = command(tr("Accounts"), u"toolbarAccounts"_s, icons::Icon::Account);
    accounts->setToolTip(tr("Name the accounts"));
    connect(accounts, &QAction::triggered, this,
            [this] { SessionCommands::manageAccounts(m_data, this->window()); });

    QAction *fold = command(tr("Fold Branches"), u"toolbarFoldBranches"_s, icons::Icon::Branch);
    fold->setCheckable(true);
    const auto showFold = [this, fold] {
        fold->setChecked(m_data.foldsBranches());
        fold->setToolTip(m_data.foldsBranches()
                             ? tr("Show the lines of the repositories and branches again")
                             : tr("Hide the lines of the repositories and branches in every "
                                  "session list. Pull requests go beside the titles."));
    };
    showFold();
    connect(fold, &QAction::triggered, this, [this](bool on) { m_data.setFoldsBranches(on); });
    connect(&data, &CollectorData::foldsBranchesChanged, fold, showFold);

    m_end = addSeparator();
    addWidget(new QuickFilters(data, look, this));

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
    m_field->addAction(icons::icon(icons::Icon::Search), QLineEdit::LeadingPosition);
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
    insert(action);
}

void AppToolBar::insert(QAction *action)
{
    insertAction(m_end, action); // before the end, once there is one
    if (m_look == ToolBarLook::IconsOnly)
        return; // the title bar's buttons are the system's
    if (auto *button = qobject_cast<QToolButton *>(widgetForAction(action)))
        AppStyle::setRaised(button);
}

QAction *AppToolBar::command(const QString &text, const QString &name, icons::Icon icon)
{
    auto *action = new QAction(icons::icon(icon), text, this);
    action->setObjectName(name);
    action->setMenuRole(QAction::NoRole);
    insert(action);
    return action;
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
