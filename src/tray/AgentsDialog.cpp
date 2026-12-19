#include "tray/AgentsDialog.h"

#include "dialogs/DialogParts.h"
#include "reporter/Agent.h"
#include "reporter/ClaudeAdapter.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>

#include <algorithm>
#include <functional>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// The first start of the hook, which is most of it, has 10 s.
constexpr auto kChangeTime = 20s;

const Agent &agentOf(const AgentAccount &account)
{
    return *agentNamed(account.folder.agent); // the list has only known ones
}

// ~/.claude-work is most likely for "work".
QString likelyAccount(const AgentFolder &folder)
{
    const QString name = QFileInfo(folder.path).fileName();
    const QString before = folder.agent + u'-';
    const qsizetype at = name.indexOf(before);
    return at < 0 ? QString() : name.sliced(at + before.size());
}

// Whose config folder it most likely is: by what is in it, then by its name.
const Agent &likelyAgent(const QString &path)
{
    const QList<const Agent *> agents = allAgents();
    for (const auto &fits :
         {std::function([&path](const Agent &agent) { return agent.hasUsed(path); }),
          std::function([&path](const Agent &agent) {
              return QFileInfo(path).fileName().contains(agent.name());
          })}) {
        const auto found = std::find_if(agents.begin(), agents.end(),
                                        [&fits](const Agent *agent) { return fits(*agent); });
        if (found != agents.end())
            return **found;
    }
    return *agents.first();
}

} // namespace

AgentsDialog::AgentsDialog(const AppPaths &paths, const QString &home, QWidget *parent)
    : QDialog(parent), m_paths(paths), m_home(home)
{
    setObjectName(u"agentsDialog"_s);
    setWindowTitle(tr("Coding Agents"));
    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("Reporter sees the sessions of the accounts that have its hooks. Each account of an "
           "agent has a config folder of its own."));
    m_list = dialogs::makeList(this, u"folders"_s,
                               {tr("Agent"), tr("Config folder"), tr("Account"), tr("Hooks")});
    m_list->setTextElideMode(Qt::ElideMiddle);
    // The long one gives way, not the first.
    m_list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_hint = dialogs::makeText(this, u"hint"_s);
    m_account = new QLineEdit(this);
    m_account->setObjectName(u"account"_s);
    m_account->setMaxLength(64);
    m_account->setPlaceholderText(tr("such as work"));
    m_account->setToolTip(tr("The dashboards show it, to tell the accounts apart. With only one "
                             "account it can stay empty."));
    m_skill = new QCheckBox(tr("&Add the command /%1").arg(kSummarySkill), this);
    m_skill->setObjectName(u"skill"_s);
    m_skill->setToolTip(tr("Typed in a session, it has the session write its own status for the "
                           "dashboards."));
    const auto button = [this](const QString &text, const QString &name) {
        auto *made = new QPushButton(text, this);
        made->setObjectName(name);
        made->setAutoDefault(false);
        return made;
    };
    m_setUp = button(tr("Install Hooks"), u"setUp"_s);
    m_remove = button(tr("Remove Hooks"), u"removeHooks"_s);
    m_add = button(tr("Add Folder..."), u"addFolder"_s);
    m_result = dialogs::makeText(this, u"result"_s);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("A&ccount:"), m_account);
    form->addRow(QString(), m_skill);
    auto *actions = new QHBoxLayout;
    actions->addWidget(m_setUp);
    actions->addWidget(m_remove);
    actions->addStretch(1);
    form->addRow(QString(), actions);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false); // Enter is for the field
    buttons->addButton(m_add, QDialogButtonBox::ActionRole);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_hint);
    layout->addLayout(form);
    layout->addWidget(m_result);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] {
        say({});
        showCurrent();
    });
    connect(m_account, &QLineEdit::textChanged, this, &AgentsDialog::update);
    connect(m_account, &QLineEdit::returnPressed, m_setUp, &QPushButton::click);
    connect(m_skill, &QCheckBox::toggled, this, &AgentsDialog::update);
    connect(m_setUp, &QPushButton::clicked, this, &AgentsDialog::setUp);
    connect(m_remove, &QPushButton::clicked, this, &AgentsDialog::clear);
    connect(m_add, &QPushButton::clicked, this, &AgentsDialog::choose);
    refresh();
    say({});
    resize(620, 420);
}

void AgentsDialog::refresh(const std::optional<AgentFolder> &choose)
{
    m_folders.clear();
    QList<AgentFolder> folders = findAgentFolders(m_paths, m_home);
    for (const AgentFolder &added : std::as_const(m_added)) {
        if (!folders.contains(added))
            folders.append(added);
    }
    for (const AgentFolder &place : std::as_const(folders))
        m_folders.append(lookAtAgentFolder(m_paths, place));
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        QTreeWidgetItem *chosen = nullptr;
        for (const AgentAccount &folder : std::as_const(m_folders)) {
            QString state;
            switch (folder.hooks) {
            case AgentHooks::State::Absent:
                state = tr("not installed");
                break;
            case AgentHooks::State::Outdated:
                state = tr("out of date");
                break;
            case AgentHooks::State::Installed:
                state = tr("installed");
                break;
            case AgentHooks::State::Unreadable:
                state = tr("cannot be read");
                break;
            }
            const QString path = QDir::toNativeSeparators(folder.folder.path);
            auto *item =
                new QTreeWidgetItem(m_list, {agentOf(folder).title(), path, folder.label, state});
            item->setToolTip(1, path);
            // The first one that wants something, unless one is asked for.
            const bool isWanting = folder.hooks != AgentHooks::State::Installed;
            if (!choose ? !chosen && isWanting : folder.folder == *choose)
                chosen = item;
        }
        if (!chosen)
            chosen = m_list->topLevelItem(0);
        if (chosen)
            m_list->setCurrentItem(chosen);
    }
    showCurrent();
}

const AgentAccount *AgentsDialog::current() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    const int row = items.isEmpty() ? -1 : m_list->indexOfTopLevelItem(items.first());
    return row >= 0 && row < m_folders.size() ? &m_folders.at(row) : nullptr;
}

void AgentsDialog::showCurrent()
{
    const AgentAccount *folder = current();
    const bool isNew = folder && folder->hooks == AgentHooks::State::Absent;
    {
        const QSignalBlocker quietAccount(m_account);
        const QSignalBlocker quietSkill(m_skill);
        m_account->setText(!folder ? QString()
                           : isNew ? likelyAccount(folder->folder)
                                   : folder->label);
        const bool hasSkill = folder && agentOf(*folder).takesSkill();
        m_skill->setChecked(hasSkill && (isNew || folder->hasSkill));
        m_skill->setVisible(!folder || hasSkill);
    }
    QString hint;
    if (!folder)
        hint = tr("No config folder was found. Start the agent once, or add the folder.");
    else if (folder->hooks == AgentHooks::State::Unreadable)
        hint =
            tr("Its %1 cannot be changed: %2.").arg(agentOf(*folder).hooks().file, folder->error);
    else if (folder->hooks == AgentHooks::State::Outdated)
        hint = tr("Its hooks are from another version, or from a copy that has moved.");
    else if (isNew && !agentOf(*folder).hasUsed(folder->folder.path))
        hint = tr("%1 has not used this folder yet. Is it the right one?")
                   .arg(agentOf(*folder).title());
    else if (folder->hooks == AgentHooks::State::Installed)
        hint = agentOf(*folder).afterInstall();
    m_hint->setText(hint);
    m_hint->setVisible(!hint.isEmpty());
    update();
    dialogs::fit(this);
}

void AgentsDialog::update()
{
    using State = AgentHooks::State;
    const AgentAccount *folder = current();
    const bool canChange = folder && !m_isBusy && folder->hooks != State::Unreadable;
    const bool differs = folder && (m_account->text().trimmed() != folder->label ||
                                    m_skill->isChecked() != folder->hasSkill);
    m_list->setEnabled(!m_isBusy);
    m_add->setEnabled(!m_isBusy);
    m_account->setEnabled(canChange);
    m_skill->setEnabled(canChange);
    m_setUp->setText(!folder || folder->hooks == State::Absent ? tr("Install Hooks")
                                                               : tr("Update Hooks"));
    m_setUp->setEnabled(canChange && (folder->hooks != State::Installed || differs));
    m_remove->setEnabled(canChange && (folder->hooks != State::Absent || folder->hasSkill));
}

void AgentsDialog::addFolder(const QString &folder)
{
    const QString path = QDir::cleanPath(QDir::fromNativeSeparators(folder));
    const AgentFolder added{likelyAgent(path).name(), path};
    // It can be in the list under another name.
    for (const AgentAccount &known : std::as_const(m_folders)) {
        if (known.folder.agent == added.agent && QFileInfo(known.folder.path) == QFileInfo(path)) {
            refresh(known.folder);
            return;
        }
    }
    m_added.append(added);
    refresh(added);
}

void AgentsDialog::choose()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Config Folder of an Agent"),
                                                             m_home, QFileDialog::ShowDirsOnly);
    if (!folder.isEmpty())
        addFolder(folder);
}

void AgentsDialog::setUp()
{
    const AgentAccount *folder = current();
    if (!folder || !m_setUp->isEnabled())
        return;
    change(tr("Installing..."),
           tr("Done. Sessions that already run take the hooks when they start the next time."),
           [place = folder->folder, account = m_account->text().trimmed(),
            withSkill = m_skill->isChecked()](const AppPaths &paths, QString *error) {
               return setUpAgentFolder(paths, place, account, withSkill, error);
           });
}

void AgentsDialog::clear()
{
    const AgentAccount *folder = current();
    if (!folder)
        return;
    change(tr("Removing..."), tr("Removed. Reporter sees no new sessions of this account."),
           [place = folder->folder](const AppPaths &paths, QString *error) {
               return clearAgentFolder(paths, place, error);
           });
}

void AgentsDialog::change(const QString &busy, const QString &doneText,
                          const std::function<bool(const AppPaths &, QString *)> &work)
{
    m_isBusy = true;
    say(busy);
    update();
    m_aside.run(
        kChangeTime,
        [work, paths = m_paths] {
            QString error;
            const bool isDone = work(paths, &error);
            return isDone ? QString() : error;
        },
        [this, doneText, place = current()->folder](const std::optional<QString> &error) {
            m_isBusy = false;
            refresh(place);
            say(!error             ? tr("It takes too long. Look again in a while.")
                : error->isEmpty() ? doneText
                                   : *error);
        });
}

void AgentsDialog::say(const QString &text)
{
    m_result->setText(text);
    m_result->setVisible(!text.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
