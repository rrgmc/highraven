// The dialog that puts the hooks into the agents' config folders, over real files and the real
// hook.
#include "support/FakeCodex.h"
#include "support/TestFolder.h"
#include "support/Wait.h"
#include "tray/AgentsDialog.h"
#include "watcher/AgentFolders.h"
#include "watcher/AgentSetup.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/ClaudeHooks.h"
#include "watcher/Skill.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{
const QString kClaude = u"claude"_s;
const QString kCodex = u"codex"_s;
} // namespace

class AgentsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        qputenv("PATH", m_path); // without the stand-in of the test before
        m_folder = std::make_unique<TestFolder>(u"data"_s);
        QVERIFY(QDir().mkpath(m_folder->filePath(u"codex"_s)));
        QVERIFY(highraven::testing::putFakeCodex(m_folder->filePath(u"codex"_s)));
        m_paths = std::make_unique<AppPaths>(m_folder->filePath(u"data"_s));
        m_home = m_folder->filePath(u"home"_s);
        QVERIFY(QDir().mkpath(m_home));
    }
    void findsTheAccounts();
    void saysWhenThereIsNone();
    void installsChangesAndRemoves();
    void putsRightWhatHasMoved();
    void theMod();
    void leavesABrokenFileAlone();
    void showsWhatWentWrong();
    void takesAFolderFromElsewhere();
    void bothAgents();
    void codexsTasks();
    void codexRefuses();
    void antigravity();
    void asksOnlyOnce();

private:
    // A config folder that Claude Code has used.
    QString account(const QString &name)
    {
        const QString folder = m_home + u'/' + name;
        QDir().mkpath(folder + u"/projects"_s);
        return folder;
    }
    static void write(const QString &file, const QByteArray &text)
    {
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        QCOMPARE(out.write(text), text.size());
    }
    static QByteArray settings(const QString &folder)
    {
        QFile file(folder + u"/settings.json"_s);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    // What the stand-in for Codex has as its setting, or nothing.
    QByteArray codexsSetting() const
    {
        QFile file(m_folder->filePath(u"codex/tasks"_s));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    const QByteArray m_path = qgetenv("PATH");
    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    QString m_home;
};

namespace
{

template <typename Widget>
Widget *part(const QDialog &dialog, const char *name)
{
    auto *widget = dialog.findChild<Widget *>(QLatin1StringView(name));
    Q_ASSERT(widget);
    return widget;
}

QString textOf(const QDialog &dialog, int row, int column)
{
    return part<QTreeWidget>(dialog, "folders")->topLevelItem(row)->text(column);
}

} // namespace

void AgentsDialogTest::findsTheAccounts()
{
    const QString work = account(u".claude-work"_s);
    const QString main = m_home + u"/.claude"_s;
    QVERIFY(QDir().mkpath(main));                        // new: nothing is in it yet
    QVERIFY(QDir().mkpath(m_home + u"/claude-notes"_s)); // somebody's own folder
    const QString other = m_folder->filePath(u"elsewhere"_s);
    QVERIFY(QDir().mkpath(other));
    QString error;
    QVERIFY(noteAgentFolder(*m_paths, {kClaude, other}, &error));
    QVERIFY(noteAgentFolder(*m_paths, {kClaude, work + u"/"_s}, &error)); // the same one
    QVERIFY(noteAgentFolder(*m_paths, {kClaude, m_home + u"/gone"_s}, &error));
    QCOMPARE(findAgentFolders(*m_paths, m_home),
             QList<AgentFolder>({{kClaude, main}, {kClaude, work}, {kClaude, other}}));
}

void AgentsDialogTest::saysWhenThereIsNone()
{
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    QCOMPARE(part<QTreeWidget>(dialog, "folders")->topLevelItemCount(), 0);
    QVERIFY(part<QLabel>(dialog, "hint")->isVisible());
    QVERIFY(!part<QPushButton>(dialog, "setUp")->isEnabled());
    QVERIFY(!part<QPushButton>(dialog, "removeHooks")->isEnabled());
    QVERIFY(part<QPushButton>(dialog, "addFolder")->isEnabled());
}

void AgentsDialogTest::installsChangesAndRemoves()
{
    const QString main = account(u".claude"_s);
    const QString work = account(u".claude-work"_s);
    write(main + u"/settings.json"_s, R"({"model": "some-model"})");
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    auto *list = part<QTreeWidget>(dialog, "folders");
    auto *skill = part<QCheckBox>(dialog, "skill");
    auto *setUp = part<QPushButton>(dialog, "setUp");
    auto *remove = part<QPushButton>(dialog, "removeHooks");
    QCOMPARE(list->topLevelItemCount(), 2);
    QVERIFY(setUp->isEnabled() && !remove->isEnabled());

    list->setCurrentItem(list->topLevelItem(1));
    QVERIFY(skill->isChecked());
    setUp->click();
    QVERIFY(!setUp->isEnabled()); // while it works
    QTRY_COMPARE(textOf(dialog, 1, 2), u"installed"_s);
    QCOMPARE(list->currentItem(), list->topLevelItem(1));
    QVERIFY(settings(work).contains("highraven-hook"));
    QVERIFY(QFile::exists(skillFile(work, kSummarySkill)));
    QVERIFY(!settings(main).contains("highraven"));
    QVERIFY(!setUp->isEnabled()); // nothing to change
    QCOMPARE(agentFolders(*m_paths), QList<AgentFolder>({{kClaude, work}}));

    skill->setChecked(false);
    QCOMPARE(setUp->text(), u"Update Hooks"_s);
    setUp->click();
    QTRY_VERIFY(list->isEnabled()); // while it works, the buttons are off too
    QVERIFY(!QFile::exists(skillFile(work, kSummarySkill)));
    QVERIFY(!setUp->isEnabled());

    list->setCurrentItem(list->topLevelItem(0));
    setUp->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"installed"_s);
    remove->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"not installed"_s);
    QVERIFY(!settings(main).contains("highraven"));
    QVERIFY(settings(main).contains(R"("model": "some-model")"));
    QVERIFY(!QFile::exists(skillFile(main, kSummarySkill)));
    QCOMPARE(textOf(dialog, 1, 2), u"installed"_s);
}

// As on a Mac whose apps were moved, where every session shows an error until this is done.
void AgentsDialogTest::putsRightWhatHasMoved()
{
    const QString main = account(u".claude"_s);
    QString error;
    AgentHooks moved(claudeHooks(), main,
                     {.hook = m_folder->filePath(u"old place/highraven-hook"_s),
                      .dataOption = m_paths->arguments()});
    QVERIFY(moved.install().error.isEmpty());
    QVERIFY(noteAgentFolder(*m_paths, {kClaude, main}, &error));
    QVERIFY(agentFoldersNeedALook(*m_paths, m_home));

    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    QCOMPARE(textOf(dialog, 0, 2), u"out of date"_s);
    QVERIFY(!part<QCheckBox>(dialog, "skill")->isChecked()); // it has none
    part<QPushButton>(dialog, "setUp")->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"installed"_s);
    QVERIFY(!settings(main).contains("old place"));
    QVERIFY(!agentFoldersNeedALook(*m_paths, m_home));
}

// Only for who asks for it.
void AgentsDialogTest::theMod()
{
    const QString main = account(u".claude"_s);
    const QString manifest = main + u"/skills/highraven/.claude-plugin/plugin.json"_s;
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    auto *mod = part<QCheckBox>(dialog, "mod");
    auto *setUp = part<QPushButton>(dialog, "setUp");
    QVERIFY(mod->isVisible() && !mod->isChecked());
    setUp->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"installed"_s);
    QVERIFY(!QFile::exists(manifest));
    QVERIFY(!setUp->isEnabled());

    mod->setChecked(true);
    QVERIFY(setUp->isEnabled());
    setUp->click();
    QTRY_VERIFY(QFile::exists(manifest));
    QTRY_VERIFY(mod->isEnabled());
    QVERIFY(mod->isChecked() && !setUp->isEnabled());

    // One of another copy counts as out of date, and is put right with the hooks.
    write(manifest, settings(main) + "Written by highraven-collector install");
    AgentsDialog again(*m_paths, m_home);
    again.show();
    QCOMPARE(textOf(again, 0, 2), u"out of date"_s);
    QVERIFY(part<QCheckBox>(again, "mod")->isChecked());
    part<QPushButton>(again, "setUp")->click();
    QTRY_COMPARE(textOf(again, 0, 2), u"installed"_s);

    part<QPushButton>(again, "removeHooks")->click();
    QTRY_COMPARE(textOf(again, 0, 2), u"not installed"_s);
    QVERIFY(!QFile::exists(manifest));
}

void AgentsDialogTest::leavesABrokenFileAlone()
{
    const QString main = account(u".claude"_s);
    const QByteArray broken = R"({"hooks": )";
    write(main + u"/settings.json"_s, broken);
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    QCOMPARE(textOf(dialog, 0, 2), u"cannot be read"_s);
    QVERIFY(part<QLabel>(dialog, "hint")->text().contains("JSON"_L1));
    QVERIFY(!part<QPushButton>(dialog, "setUp")->isEnabled());
    QVERIFY(!part<QPushButton>(dialog, "removeHooks")->isEnabled());
    QCOMPARE(settings(main), broken);
}

void AgentsDialogTest::showsWhatWentWrong()
{
    const QString main = account(u".claude"_s);
    const AppPaths paths(m_folder->filePath(u"Ann's data"_s)); // the skill cannot have it
    AgentsDialog dialog(paths, m_home);
    dialog.show();
    part<QPushButton>(dialog, "setUp")->click();
    auto *result = part<QLabel>(dialog, "result");
    QTRY_VERIFY(result->text().contains("quote"_L1));
    QCOMPARE(settings(main), QByteArray());
    QCOMPARE(textOf(dialog, 0, 2), u"not installed"_s);
    QVERIFY(part<QPushButton>(dialog, "setUp")->isEnabled());
}

void AgentsDialogTest::takesAFolderFromElsewhere()
{
    account(u".claude"_s);
    const QString other = m_folder->filePath(u"elsewhere"_s);
    QVERIFY(QDir().mkpath(other));
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    auto *list = part<QTreeWidget>(dialog, "folders");
    dialog.addFolder(other);
    dialog.addFolder(other + u'/');
    QCOMPARE(list->topLevelItemCount(), 2);
    QCOMPARE(list->currentItem(), list->topLevelItem(1));
    QVERIFY(part<QLabel>(dialog, "hint")->isVisible()); // it does not look like one
    part<QPushButton>(dialog, "setUp")->click();
    QTRY_COMPARE(textOf(dialog, 1, 2), u"installed"_s);
    QVERIFY(settings(other).contains("highraven-hook"));

    const AgentsDialog again(*m_paths, m_home);
    QCOMPARE(part<QTreeWidget>(again, "folders")->topLevelItemCount(), 2);
}

void AgentsDialogTest::bothAgents()
{
    const QString claude = account(u".claude"_s);
    const QString codex = m_home + u"/.codex-work"_s;
    QVERIFY(QDir().mkpath(codex + u"/sessions"_s));
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    auto *list = part<QTreeWidget>(dialog, "folders");
    auto *skill = part<QCheckBox>(dialog, "skill");
    auto *hint = part<QLabel>(dialog, "hint");
    QCOMPARE(list->topLevelItemCount(), 2);
    QCOMPARE(textOf(dialog, 0, 0), u"Claude Code"_s);
    QCOMPARE(textOf(dialog, 1, 0), u"Codex"_s);
    QVERIFY(skill->isVisible() && skill->text().contains("/highraven-summary"_L1));
    // However long the folders' names are, what is said of them shows.
    QVERIFY(list->columnViewportPosition(2) + list->columnWidth(2) <= list->viewport()->width());

    list->setCurrentItem(list->topLevelItem(1));
    QVERIFY(skill->isVisible() && skill->isChecked());
    QVERIFY(
        skill->text().contains("$highraven-summary, $highraven-progress and $highraven-open"_L1));
    QVERIFY(!skill->toolTip().contains("every 10 minutes"_L1)); // it has no intervals
    part<QPushButton>(dialog, "setUp")->click();
    QTRY_COMPARE(textOf(dialog, 1, 2), u"installed"_s);
    QVERIFY(hint->isVisible() && hint->text().contains("/hooks"_L1)); // to trust them
    QFile hooks(codex + u"/hooks.json"_s);
    QVERIFY(hooks.open(QIODevice::ReadOnly));
    const QByteArray text = hooks.readAll();
    hooks.close();
    QVERIFY(text.contains("--agent codex"));
    QVERIFY(QFile::exists(skillFile(codex, kSummarySkill)));
    QCOMPARE(settings(claude), QByteArray());
    QCOMPARE(agentFolders(*m_paths), QList<AgentFolder>({{kCodex, codex}}));

    part<QPushButton>(dialog, "removeHooks")->click();
    QTRY_COMPARE(textOf(dialog, 1, 2), u"not installed"_s);
    // One from elsewhere, by its name.
    const QString other = m_folder->filePath(u"codex two"_s);
    QVERIFY(QDir().mkpath(other));
    dialog.addFolder(other);
    QCOMPARE(list->indexOfTopLevelItem(list->currentItem()), 2);
    QCOMPARE(textOf(dialog, 2, 0), u"Codex"_s);
}

// It is offered for a new folder, and shown as it is for one that has the hooks.
void AgentsDialogTest::codexsTasks()
{
    QVERIFY(QDir().mkpath(m_home + u"/.codex/sessions"_s));
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    auto *tasks = part<QCheckBox>(dialog, "tasks");
    auto *hint = part<QLabel>(dialog, "hint");
    auto *setUp = part<QPushButton>(dialog, "setUp");
    const auto isOffered = [hint] { return hint->text().contains("task list is off"_L1); };
    QVERIFY(tasks->isVisible() && tasks->isEnabled() && tasks->isChecked());
    QVERIFY(tasks->text().contains("Codex"_L1));
    tasks->setChecked(false);
    setUp->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"installed"_s);
    QTRY_VERIFY(isOffered());
    QVERIFY(hint->text().contains("/hooks"_L1)); // which is still to be done as well
    QCOMPARE(codexsSetting(), QByteArray());     // left out, it stays as it was
    QVERIFY(tasks->isEnabled() && !tasks->isChecked() && !setUp->isEnabled());

    tasks->setChecked(true);
    QVERIFY(setUp->isEnabled());
    setUp->click();
    QTRY_COMPARE(codexsSetting(), QByteArray("true"));
    QTRY_VERIFY(tasks->isEnabled());
    QVERIFY(tasks->isChecked() && !isOffered() && !setUp->isEnabled());

    AgentsDialog again(*m_paths, m_home);
    again.show();
    QTRY_VERIFY(part<QCheckBox>(again, "tasks")->isEnabled());
    QVERIFY(part<QCheckBox>(again, "tasks")->isChecked());

    tasks->setChecked(false);
    setUp->click();
    QTRY_COMPARE(codexsSetting(), QByteArray("false"));
    QTRY_VERIFY(isOffered());
    // Taking the hooks out is no reason to change how Codex works.
    QFile file(m_folder->filePath(u"codex/tasks"_s));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("true");
    file.close();
    part<QPushButton>(dialog, "removeHooks")->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"not installed"_s);
    QCOMPARE(codexsSetting(), QByteArray("true"));
}

void AgentsDialogTest::codexRefuses()
{
    QVERIFY(QDir().mkpath(m_home + u"/.codex/sessions"_s));
    write(m_folder->filePath(u"codex/refuse"_s), "");
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    part<QPushButton>(dialog, "setUp")->click();
    auto *result = part<QLabel>(dialog, "result");
    QTRY_VERIFY(result->text().contains("the file is broken"_L1));
    QVERIFY(result->text().contains("hooks are in"_L1));
    QCOMPARE(textOf(dialog, 0, 2), u"installed"_s);
}

void AgentsDialogTest::antigravity()
{
    QVERIFY(QDir().mkpath(m_home + u"/.gemini/config"_s));
    QVERIFY(QDir().mkpath(m_home + u"/.gemini/antigravity-cli"_s)); // which has been used
    AgentsDialog dialog(*m_paths, m_home);
    dialog.show();
    auto *list = part<QTreeWidget>(dialog, "folders");
    QCOMPARE(list->topLevelItemCount(), 1);
    QCOMPARE(textOf(dialog, 0, 0), u"Antigravity"_s);
    list->setCurrentItem(list->topLevelItem(0));
    auto *skill = part<QCheckBox>(dialog, "skill");
    QVERIFY(skill->isVisible() && skill->isChecked());
    QVERIFY(!skill->toolTip().contains("every 10 minutes"_L1)); // it has no intervals
    QVERIFY(!part<QCheckBox>(dialog, "tasks")->isVisible());    // it always keeps one
    part<QPushButton>(dialog, "setUp")->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"installed"_s);
    QVERIFY(QFile::exists(skillFile(m_home + u"/.gemini/config"_s, kSummarySkill)));
    QFile hooks(m_home + u"/.gemini/config/hooks.json"_s);
    QVERIFY(hooks.open(QIODevice::ReadOnly));
    QVERIFY(hooks.readAll().contains("--agent antigravity"));
    hooks.close();
    QFile settings(m_home + u"/.gemini/antigravity-cli/settings.json"_s);
    QVERIFY(settings.open(QIODevice::ReadOnly));
    QVERIFY(settings.readAll().contains("--status-line"));
    settings.close();
    part<QPushButton>(dialog, "removeHooks")->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"not installed"_s);
    QVERIFY(settings.open(QIODevice::ReadOnly));
    QVERIFY(!settings.readAll().contains("highraven"));
}

void AgentsDialogTest::asksOnlyOnce()
{
    QVERIFY(!agentFoldersNeedALook(*m_paths, m_home)); // no Claude Code here
    account(u".claude"_s);
    QVERIFY(agentFoldersNeedALook(*m_paths, m_home));
    startAgentFolders(*m_paths);
    QVERIFY(!agentFoldersNeedALook(*m_paths, m_home));
    QString error;
    QVERIFY(noteAgentFolder(*m_paths, {kClaude, m_home + u"/.claude"_s}, &error));
    startAgentFolders(*m_paths);
    QCOMPARE(agentFolders(*m_paths).size(), 1);
    QVERIFY(!agentFoldersNeedALook(*m_paths, m_home)); // the user has taken them out
}

QTEST_MAIN(AgentsDialogTest)
#include "tst_agentsdialog.moc"
