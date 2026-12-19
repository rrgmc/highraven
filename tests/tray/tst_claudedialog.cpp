// The dialog that puts the hooks into Claude Code's config folders, over real files and the real
// hook.
#include "reporter/AgentFolders.h"
#include "reporter/AgentSetup.h"
#include "reporter/ClaudeHooks.h"
#include "reporter/Skill.h"
#include "support/TestFolder.h"
#include "tray/ClaudeDialog.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTest>
#include <QTreeWidget>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{
const QString kClaude = u"claude"_s;
} // namespace

class ClaudeDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_folder = std::make_unique<TestFolder>(u"data"_s);
        m_paths = std::make_unique<AppPaths>(m_folder->filePath(u"data"_s));
        m_home = m_folder->filePath(u"home"_s);
        QVERIFY(QDir().mkpath(m_home));
    }
    void findsTheAccounts();
    void saysWhenThereIsNone();
    void installsChangesAndRemoves();
    void putsRightWhatHasMoved();
    void leavesABrokenFileAlone();
    void showsWhatWentWrong();
    void takesAFolderFromElsewhere();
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

void ClaudeDialogTest::findsTheAccounts()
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

void ClaudeDialogTest::saysWhenThereIsNone()
{
    ClaudeDialog dialog(*m_paths, m_home);
    dialog.show();
    QCOMPARE(part<QTreeWidget>(dialog, "folders")->topLevelItemCount(), 0);
    QVERIFY(part<QLabel>(dialog, "hint")->isVisible());
    QVERIFY(!part<QPushButton>(dialog, "setUp")->isEnabled());
    QVERIFY(!part<QPushButton>(dialog, "removeHooks")->isEnabled());
    QVERIFY(part<QPushButton>(dialog, "addFolder")->isEnabled());
}

void ClaudeDialogTest::installsChangesAndRemoves()
{
    const QString main = account(u".claude"_s);
    const QString work = account(u".claude-work"_s);
    write(main + u"/settings.json"_s, R"({"model": "some-model"})");
    ClaudeDialog dialog(*m_paths, m_home);
    dialog.show();
    auto *list = part<QTreeWidget>(dialog, "folders");
    auto *label = part<QLineEdit>(dialog, "account");
    auto *skill = part<QCheckBox>(dialog, "skill");
    auto *setUp = part<QPushButton>(dialog, "setUp");
    auto *remove = part<QPushButton>(dialog, "removeHooks");
    QCOMPARE(list->topLevelItemCount(), 2);
    QCOMPARE(label->text(), QString());
    QVERIFY(setUp->isEnabled() && !remove->isEnabled());

    list->setCurrentItem(list->topLevelItem(1));
    QCOMPARE(label->text(), u"work"_s); // from its name
    QVERIFY(skill->isChecked());
    setUp->click();
    QVERIFY(!setUp->isEnabled()); // while it works
    QTRY_COMPARE(textOf(dialog, 1, 2), u"installed"_s);
    QCOMPARE(textOf(dialog, 1, 1), u"work"_s);
    QCOMPARE(list->currentItem(), list->topLevelItem(1));
    QCOMPARE(lookAtAgentFolder(*m_paths, {kClaude, work}).label, u"work"_s);
    QVERIFY(settings(work).contains("highraven-hook"));
    QVERIFY(QFile::exists(skillFile(work)));
    QVERIFY(!settings(main).contains("highraven"));
    QVERIFY(!setUp->isEnabled()); // nothing to change
    QCOMPARE(agentFolders(*m_paths), QList<AgentFolder>({{kClaude, work}}));

    label->setText(u"the office"_s);
    skill->setChecked(false);
    QCOMPARE(setUp->text(), u"Update Hooks"_s);
    setUp->click();
    QTRY_COMPARE(textOf(dialog, 1, 1), u"the office"_s);
    QVERIFY(!settings(work).contains("\"work\""));
    QVERIFY(!QFile::exists(skillFile(work)));

    list->setCurrentItem(list->topLevelItem(0));
    setUp->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"installed"_s);
    QVERIFY(!settings(main).contains("--account"));
    remove->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"not installed"_s);
    QVERIFY(!settings(main).contains("highraven"));
    QVERIFY(settings(main).contains(R"("model": "some-model")"));
    QVERIFY(!QFile::exists(skillFile(main)));
    QCOMPARE(textOf(dialog, 1, 2), u"installed"_s);
}

// As on a Mac whose apps were moved, where every session shows an error until this is done.
void ClaudeDialogTest::putsRightWhatHasMoved()
{
    const QString main = account(u".claude"_s);
    QString error;
    AgentHooks moved(claudeHooks(), main,
                     {.hook = m_folder->filePath(u"old place/highraven-hook"_s),
                      .account = u"home"_s,
                      .dataOption = m_paths->arguments()});
    QVERIFY(moved.install().error.isEmpty());
    QVERIFY(noteAgentFolder(*m_paths, {kClaude, main}, &error));
    QVERIFY(agentFoldersNeedALook(*m_paths, m_home));

    ClaudeDialog dialog(*m_paths, m_home);
    dialog.show();
    QCOMPARE(textOf(dialog, 0, 2), u"out of date"_s);
    QCOMPARE(part<QLineEdit>(dialog, "account")->text(), u"home"_s);
    QVERIFY(!part<QCheckBox>(dialog, "skill")->isChecked()); // it has none
    part<QPushButton>(dialog, "setUp")->click();
    QTRY_COMPARE(textOf(dialog, 0, 2), u"installed"_s);
    QVERIFY(!settings(main).contains("old place"));
    QCOMPARE(textOf(dialog, 0, 1), u"home"_s);
    QVERIFY(!agentFoldersNeedALook(*m_paths, m_home));
}

void ClaudeDialogTest::leavesABrokenFileAlone()
{
    const QString main = account(u".claude"_s);
    const QByteArray broken = R"({"hooks": )";
    write(main + u"/settings.json"_s, broken);
    ClaudeDialog dialog(*m_paths, m_home);
    dialog.show();
    QCOMPARE(textOf(dialog, 0, 2), u"cannot be read"_s);
    QVERIFY(part<QLabel>(dialog, "hint")->text().contains("JSON"_L1));
    QVERIFY(!part<QPushButton>(dialog, "setUp")->isEnabled());
    QVERIFY(!part<QPushButton>(dialog, "removeHooks")->isEnabled());
    QCOMPARE(settings(main), broken);
}

void ClaudeDialogTest::showsWhatWentWrong()
{
    const QString main = account(u".claude"_s);
    ClaudeDialog dialog(*m_paths, m_home);
    dialog.show();
    part<QLineEdit>(dialog, "account")->setText(u"Ann's"_s); // the skill cannot have it
    part<QPushButton>(dialog, "setUp")->click();
    auto *result = part<QLabel>(dialog, "result");
    QTRY_VERIFY(result->text().contains("quote"_L1));
    QCOMPARE(settings(main), QByteArray());
    QCOMPARE(textOf(dialog, 0, 2), u"not installed"_s);
    QVERIFY(part<QPushButton>(dialog, "setUp")->isEnabled());
}

void ClaudeDialogTest::takesAFolderFromElsewhere()
{
    account(u".claude"_s);
    const QString other = m_folder->filePath(u"elsewhere"_s);
    QVERIFY(QDir().mkpath(other));
    ClaudeDialog dialog(*m_paths, m_home);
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

    const ClaudeDialog again(*m_paths, m_home);
    QCOMPARE(part<QTreeWidget>(again, "folders")->topLevelItemCount(), 2);
}

void ClaudeDialogTest::asksOnlyOnce()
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

QTEST_MAIN(ClaudeDialogTest)
#include "tst_claudedialog.moc"
