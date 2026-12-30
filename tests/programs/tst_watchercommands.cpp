// The commands of highraven-collector for this computer's agents, each as a process of its own, on
// folders of the test.
#include "platform/channel/UiChannel.h"
#include "platform/core/AppPaths.h"
#include "platform/core/InstanceLock.h"
#include "support/FakeCodex.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/Skill.h"
#include "watcher/Spool.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>

#include <chrono>
#include <future>
#include <memory>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class WatcherCommandsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void wrongUse_data();
    void wrongUse();
    void startsAndStops();
    void aConfigThatIsWrong();
    void installsAndUninstalls();
    void uninstallsEverywhere();
    void installsForCodex();
    void turnsOnTheTaskList();
    void installsForAntigravity();
    void installsTheMod();
    void writesTheSkill();
    void theSkillsCommandLine_data();
    void theSkillsCommandLine();
    void summaryWithWatcher();
    void keepsReportsWithoutWatcher();
    void pausesAndResumes();
    void sessionsThatNobodyKnows();
    void opensTheSession();

private:
    struct Said {
        int code = -1;
        QString output;
        QString error;
    };
    Said run(const QStringList &arguments, const QString &session = {});
    QString at(const QString &name) const { return m_folder->filePath(name); }
    bool isWatcherRunning() const;
    QList<Spool::File> spooled() const { return Spool(*m_paths).files(); }

    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    bool m_hasCodex = false; // a stand-in for it
};

void WatcherCommandsTest::init()
{
    m_folder = std::make_unique<TestFolder>(u"data"_s);
    m_paths = std::make_unique<AppPaths>(at(u"data"_s));
    m_hasCodex = false;
    QVERIFY(QDir().mkpath(at(u"home"_s)));
}

// A Watcher that `start` or a command left running is a process of its own.
void WatcherCommandsTest::cleanup()
{
    if (isWatcherRunning())
        run({u"stop"_s});
    QVERIFY2(!isWatcherRunning(), "a Watcher was left running");
    QCOMPARE(QDir(at(u"home"_s)).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
             QStringList()); // everything stays in its data folder
}

bool WatcherCommandsTest::isWatcherRunning() const
{
    InstanceLock lock(*m_paths, App::Watcher);
    return lock.take() == InstanceLock::Result::AlreadyRunning;
}

WatcherCommandsTest::Said WatcherCommandsTest::run(const QStringList &arguments,
                                                   const QString &session)
{
    // Of the part that watches, on a computer that has nothing yet.
    QStringList command = arguments;
    if (QStringList{u"run"_s, u"start"_s, u"stop"_s, u"status"_s}.contains(command.value(0)) &&
        command.size() == 1)
        command.append(u"watching"_s);
    Program program(u"highraven-collector"_s, QStringList{u"--data"_s, at(u"data"_s)} + command,
                    at(u"home"_s));
    QProcessEnvironment environment = program.process().processEnvironment();
    // Of a session that runs this test.
    for (const QString &name :
         {u"CLAUDE_CODE_SESSION_ID"_s, u"CODEX_SESSION_ID"_s, u"ANTIGRAVITY_CONVERSATION_ID"_s,
          u"ANTIGRAVITY_ROOT_CONVERSATION_ID"_s})
        environment.remove(name);
    environment.insert(u"CODEX_HOME"_s, at(u"codex home"_s));
    // A real Codex of this computer is not to be found. Qt still is.
    QStringList path = environment.value(u"PATH"_s).split(QDir::listSeparator());
    path.removeIf([](const QString &folder) {
        return !QDir(folder).entryList({u"codex"_s, u"codex.*"_s}, QDir::Files).isEmpty();
    });
    environment.insert(u"PATH"_s, path.join(QDir::listSeparator()));
    if (m_hasCodex)
        highraven::testing::addFakeCodex(at(u"codex"_s), environment);
    for (const QString &name : {u"LOCALAPPDATA"_s, u"APPDATA"_s})
        environment.insert(name, at(u"nothing"_s));
    if (!session.isEmpty())
        environment.insert(u"CLAUDE_CODE_SESSION_ID"_s, session);
    program.process().setProcessEnvironment(environment);
    if (!program.run())
        qWarning("%s", qPrintable(program.process().errorString()));
    return {program.process().exitCode(), QString::fromUtf8(program.output()).trimmed(),
            QString::fromUtf8(program.errorOutput()).trimmed()};
}

void WatcherCommandsTest::wrongUse_data()
{
    QTest::addColumn<QStringList>("arguments");
    QTest::addColumn<QString>("says");
    QTest::newRow("unknown") << QStringList{u"dance"_s} << u"unknown command"_s;
    QTest::newRow("more than run") << QStringList{u"run"_s, u"fast"_s} << u"watching"_s;
    QTest::newRow("an unknown option") << QStringList{u"stop"_s, u"--now"_s} << u"watching"_s;
    QTest::newRow("install without a folder") << QStringList{u"install"_s} << u"--dir"_s;
    QTest::newRow("another agent")
        << QStringList{u"install"_s, u"--agent"_s, u"x"_s, u"--dir"_s, u"."_s} << u"agent"_s;
    QTest::newRow("summary without a text") << QStringList{u"summary"_s} << u"--text"_s;
    QTest::newRow("collectors, unknown")
        << QStringList{u"collectors"_s, u"dance"_s} << u"collectors"_s;
    QTest::newRow("link without an address") << QStringList{u"link"_s} << u"--pr"_s;
    QTest::newRow("open for another agent")
        << QStringList{u"open"_s, u"--session"_s, u"s1"_s, u"--agent"_s, u"x"_s} << u"agent"_s;
    QTest::newRow("link to something else")
        << QStringList{u"link"_s, u"--pr"_s, u"https://example.com/x"_s}
        << u"not the address of a pull"_s;
}

void WatcherCommandsTest::wrongUse()
{
    QFETCH(QStringList, arguments);
    QFETCH(QString, says);
    const Said said = run(arguments);
    QCOMPARE(said.code, 2);
    QCOMPARE(said.output, QString());
    QVERIFY2(said.error.contains(says), qPrintable(said.error));
    QVERIFY2(said.error.contains("usage: "_L1), qPrintable(said.error));
}

void WatcherCommandsTest::startsAndStops()
{
    Said said = run({u"status"_s});
    QCOMPARE(said.code, 1);
    QVERIFY2(said.output.startsWith("not running"_L1), qPrintable(said.output));
    QCOMPARE(run({u"stop"_s}).code, 0); // it stays stopped
    said = run({u"status"_s});
    QCOMPARE(said.code, 1);
    QVERIFY2(said.output.startsWith("stopped on purpose"_L1), qPrintable(said.output));

    said = run({u"start"_s}); // from there too
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QVERIFY2(said.output.startsWith("started"_L1), qPrintable(said.output));
    QVERIFY(isWatcherRunning());
    QCOMPARE(run({u"start"_s}).output, u"already running"_s);

    said = run({u"status"_s});
    QCOMPARE(said.code, 0);
    QVERIFY2(said.output.startsWith("running: version "_L1), qPrintable(said.output));
    QVERIFY2(said.output.contains("no collector is paired"_L1), qPrintable(said.output));
    QVERIFY2(said.output.contains("automatic summaries: off"_L1), qPrintable(said.output));
    QVERIFY(said.output.contains("automatic progress reports: off"_L1));
    QVERIFY(QFile::exists(m_paths->dataFolder(App::Watcher) + u"/watcher.log"_s));

    said = run({u"stop"_s});
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QVERIFY(!isWatcherRunning());
    said = run({u"status"_s});
    QCOMPARE(said.code, 1);
    QVERIFY2(said.output.startsWith("stopped on purpose"_L1), qPrintable(said.output));
}

void WatcherCommandsTest::aConfigThatIsWrong()
{
    QVERIFY(QDir().mkpath(m_paths->dataFolder(App::Watcher)));
    QFile config(m_paths->configFile(App::Watcher));
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write("{\"heartbeat_seconds\": \"often\"}");
    config.close();
    for (const QString &command : {u"start"_s, u"run"_s}) {
        const Said said = run({command});
        QCOMPARE(said.code, 1);
        QVERIFY2(said.error.contains("heartbeat_seconds"_L1), qPrintable(said.error));
    }
}

void WatcherCommandsTest::installsAndUninstalls()
{
    const QString folder = at(u"config folder"_s);
    QVERIFY(QDir().mkpath(folder));
    QFile settings(folder + u"/settings.json"_s);
    const QByteArray before = "{\n  \"model\": \"some-model\"\n}\n";
    QVERIFY(settings.open(QIODevice::WriteOnly));
    settings.write(before);
    settings.close();
    const QStringList there{u"--dir"_s, folder};

    Said said = run(QStringList{u"install"_s} + there);
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QVERIFY2(said.output.contains("hooks installed in"_L1), qPrintable(said.output));
    QVERIFY2(said.output.contains("highraven-backup"_L1), qPrintable(said.output));
    QVERIFY(settings.open(QIODevice::ReadOnly));
    const QByteArray installed = settings.readAll();
    settings.close();
    QVERIFY(installed.contains("highraven-hook"));
    QVERIFY(installed.contains("some-model"));
    QVERIFY(QJsonDocument::fromJson(installed).isObject());

    said = run(QStringList{u"status"_s} + there);
    QVERIFY2(said.output.endsWith(": installed"_L1), qPrintable(said.output));
    said = run(QStringList{u"install"_s} + there);
    QVERIFY2(said.output.contains("has the hooks already"_L1), qPrintable(said.output));

    said = run({u"uninstall"_s, u"--dir"_s, folder});
    QCOMPARE(said.code, 0);
    QVERIFY(settings.open(QIODevice::ReadOnly));
    QCOMPARE(settings.readAll(), before);
    settings.close();
    said = run(QStringList{u"status"_s} + there);
    QVERIFY2(said.output.endsWith(": not installed"_L1), qPrintable(said.output));
}

// What a setup runs before it takes the programs away.
void WatcherCommandsTest::uninstallsEverywhere()
{
    QCOMPARE(run({u"uninstall"_s}).output, u"no folder has had our hooks"_s);
    const QString one = at(u"config one"_s);
    const QString two = at(u"config two"_s);
    const QString gone = at(u"config gone"_s);
    for (const QString &folder : {one, two, gone}) {
        QVERIFY(QDir().mkpath(folder));
        QCOMPARE(run({u"install"_s, u"--dir"_s, folder}).code, 0);
    }
    QVERIFY(QFile::exists(skillFile(two, kSummarySkill)));
    QFile other(one + u"/skills/highraven-summary/SKILL.md"_s); // someone's own by now
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.write("mine");
    other.close();
    QVERIFY(QDir(gone).removeRecursively());

    const Said said = run({u"uninstall"_s});
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QCOMPARE(said.error, QString());
    for (const QString &folder : {one, two}) {
        QFile settings(folder + u"/settings.json"_s);
        QVERIFY(!settings.open(QIODevice::ReadOnly) ||
                !settings.readAll().contains("highraven-hook"));
    }
    QVERIFY(other.exists());
    for (const QString &name : ourSkills())
        QVERIFY(!QFile::exists(skillFile(two, name)));
    QVERIFY(!QFile::exists(gone));
}

void WatcherCommandsTest::installsForCodex()
{
    const QString folder = at(u"codex home"_s); // the one of CODEX_HOME
    Said said = run({u"install"_s, u"--agent"_s, u"codex"_s});
    QCOMPARE(said.code, 1);
    QVERIFY2(said.error.contains("is no folder"_L1), qPrintable(said.error));
    QVERIFY(!QFile::exists(folder)); // nor is one made for a typing error
    QVERIFY(QDir().mkpath(folder));
    said = run({u"install"_s, u"--agent"_s, u"codex"_s});
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QVERIFY2(said.output.contains("hooks.json"_L1), qPrintable(said.output));
    QVERIFY2(said.output.contains("/hooks in Codex"_L1), qPrintable(said.output));
    QFile hooks(folder + u"/hooks.json"_s);
    QVERIFY(hooks.open(QIODevice::ReadOnly));
    QVERIFY(hooks.readAll().contains("--agent codex"));
    hooks.close();

    said = run({u"status"_s, u"--dir"_s, folder}); // it is known
    QVERIFY2(said.output.contains(": installed"_L1), qPrintable(said.output));
#ifdef Q_OS_WIN // elsewhere one can be in a folder that every user has
    QVERIFY2(said.output.contains("is not known: codex was not found"_L1), qPrintable(said.output));
#endif

    for (const QString &one : ourSkills()) {
        QFile file(skillFile(folder, one));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray skill = file.readAll();
        QVERIFY(skill.contains("only when the user runs $" + one.toUtf8()));
        for (const QByteArray &before : {" /"_ba, "`/"_ba}) // the program's path may have it
            QVERIFY(!skill.contains(before + one.toUtf8()));
        QVERIFY(!skill.contains("Cron") && !skill.contains("milestone"));
        QCOMPARE(skill.count('%'), one == kProgressSkill ? 3 : 0); // of "65%" and "75%"
    }

    const QString claude = at(u"claude home"_s);
    QVERIFY(QDir().mkpath(claude));
    QCOMPARE(run({u"install"_s, u"--dir"_s, claude}).code, 0);
    QCOMPARE(run({u"uninstall"_s, u"--agent"_s, u"codex"_s}).code, 0);
    for (const QString &one : ourSkills())
        QVERIFY(!QFile::exists(skillFile(folder, one)));
    QVERIFY(!hooks.open(QIODevice::ReadOnly) || !hooks.readAll().contains("highraven"));
    said = run({u"status"_s, u"--dir"_s, claude});
    QVERIFY2(said.output.endsWith(": installed"_L1), qPrintable(said.output));
}

void WatcherCommandsTest::turnsOnTheTaskList()
{
    const QString folder = at(u"codex home"_s);
    QVERIFY(QDir().mkpath(folder + u"/sessions"_s)); // it has been used
    QProcessEnvironment unused;
    QVERIFY(highraven::testing::putFakeCodex(at(u"codex"_s), unused));
    m_hasCodex = true;
    const QStringList install{u"install"_s, u"--agent"_s, u"codex"_s};
    const auto setting = [this] {
        QFile file(at(u"codex/tasks"_s));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    Said said = run(install);
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QCOMPARE(setting(), QByteArray("true"));
    const QStringList status{u"status"_s, u"--agent"_s, u"codex"_s};
    said = run(status);
    QVERIFY2(!said.output.contains("This turns it on"_L1), qPrintable(said.output));

    QVERIFY(QFile::remove(at(u"codex/tasks"_s))); // off, as it is without a word
    said = run(status);
    QVERIFY2(said.output.contains("This turns it on: install --agent codex"_L1),
             qPrintable(said.output));
    const QString other = at(u"codex two"_s); // of another account, which the command then names
    QVERIFY(QDir().mkpath(other + u"/sessions"_s));
    said = run(status + QStringList{u"--dir"_s, other});
    QVERIFY2(said.output.contains(": not installed"_L1), qPrintable(said.output));

    // One that refuses it has its hooks all the same.
    QFile refuse(at(u"codex/refuse"_s));
    QVERIFY(refuse.open(QIODevice::WriteOnly));
    refuse.close();
    said = run(install + QStringList{u"--dir"_s, other});
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QVERIFY2(said.output.contains("did not take the setting"_L1), qPrintable(said.output));
}

void WatcherCommandsTest::installsTheMod()
{
    const QString folder = at(u"config"_s);
    QVERIFY(QDir().mkpath(folder));
    QFile module(folder + u"/skills/highraven/hooks/register.ts"_s);
    const QStringList install{u"install"_s, u"--dir"_s, folder};
    const QStringList status{u"status"_s, u"--dir"_s, folder};
    QCOMPARE(run(install).code, 0);
    QVERIFY(module.open(QIODevice::ReadOnly));
    const QByteArray text = module.readAll();
    module.close();
    QVERIFY(text.contains("highraven-hook") && text.contains("--live-only"));
    Said said = run(status);
    QVERIFY2(said.output.contains(": installed"_L1), qPrintable(said.output));

    QVERIFY(module.open(QIODevice::WriteOnly));
    module.write("// Written by highraven-collector install, some time ago\n");
    module.close();
    said = run(status);
    QVERIFY2(said.output.contains("not as `install`"_L1), qPrintable(said.output));
    QCOMPARE(run(install).code, 0);
    QVERIFY(module.open(QIODevice::ReadOnly));
    QCOMPARE(module.readAll(), text);
    module.close();

    QCOMPARE(run({u"uninstall"_s, u"--dir"_s, folder}).code, 0);
    QVERIFY(!QFileInfo::exists(folder + u"/skills/highraven"_s));
    QVERIFY(!QFileInfo::exists(skillFile(folder, kSummarySkill)));
}

void WatcherCommandsTest::installsForAntigravity()
{
    const QString folder = at(u"antigravity home/config"_s);
    QVERIFY(QDir().mkpath(folder));
    QVERIFY(QDir().mkpath(at(u"antigravity home/antigravity-cli"_s)));
    const auto hasLine = [this] {
        QFile file(at(u"antigravity home/antigravity-cli/settings.json"_s));
        return file.open(QIODevice::ReadOnly) && file.readAll().contains("--status-line");
    };
    const QString name = folder + u"/hooks.json"_s;
    const auto write = [&name](const QByteArray &text) {
        QFile file(name);
        return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
    };
    const auto text = [&name] {
        QFile file(name);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QStringList there{u"--agent"_s, u"antigravity"_s, u"--dir"_s, folder};
    const QByteArray broken = "{\"other\": ";
    QVERIFY(write(broken));
    Said said = run(QStringList{u"install"_s} + there);
    QCOMPARE(said.code, 1);
    QVERIFY(!said.error.isEmpty());
    QCOMPARE(text(), broken);

    const QByteArray other = "{\n  \"other\": {\"Stop\": []}\n}\n";
    QVERIFY(write(other));
    said = run(QStringList{u"install"_s} + there);
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QVERIFY2(said.output.contains("Restart Antigravity"_L1), qPrintable(said.output));
    QVERIFY(text().contains("--agent antigravity"));
    QVERIFY(hasLine());
    said = run({u"status"_s, u"--dir"_s, folder}); // it is known
    QVERIFY2(said.output.contains(": installed"_L1), qPrintable(said.output));

    // Its skills name no tools of Claude Code, and no interval that nothing would keep.
    for (const QString &one : ourSkills()) {
        QFile file(skillFile(folder, one));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray skill = file.readAll();
        QVERIFY(skill.startsWith("---\nname: " + one.toUtf8() + "\ndescription: "));
        QVERIFY(!skill.contains("Cron") && !skill.contains("argument-hint"));
        QVERIFY(!skill.contains("every 10m") && !skill.contains("scheduled"));
        QCOMPARE(skill.count('%'), one == kProgressSkill ? 3 : 0); // of "65%" and "75%"
        QCOMPARE(
            run({u"skill"_s, u"--agent"_s, u"antigravity"_s, u"--name"_s, one}).output.toUtf8(),
            skill.trimmed());
    }

    QCOMPARE(run({u"uninstall"_s}).code, 0);
    QCOMPARE(text(), other);
    QVERIFY(!hasLine());
    for (const QString &one : ourSkills())
        QVERIFY(!QFile::exists(skillFile(folder, one)));
}

void WatcherCommandsTest::writesTheSkill()
{
    const QString folder = at(u"config"_s);
    QVERIFY(QDir().mkpath(folder));
    Said said = run({u"skill"_s, u"--dir"_s, folder});
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QFile file(skillFile(folder, kSummarySkill));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray text = file.readAll();
    file.close();
    QVERIFY(text.startsWith("---\nname: highraven-summary\n"));
    QVERIFY(!text.contains(" summary --text")); // its text would be run by a shell
    QVERIFY(text.contains(" link --pr 'URL'"));
    QVERIFY(!text.contains('\\')); // which bash would take away
    QCOMPARE(text.count('%'), 0);
    QCOMPARE(run({u"skill"_s, u"--dir"_s, folder}).code, 0); // over our own

    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("my own skill\n");
    file.close();
    said = run({u"skill"_s, u"--dir"_s, folder});
    QCOMPARE(said.code, 1);
    QVERIFY2(said.error.contains("someone else"_L1), qPrintable(said.error));
    QCOMPARE(run({u"skill"_s, u"--dir"_s, folder, u"--force"_s}).code, 0);
    QVERIFY(run({u"skill"_s}).output.startsWith("---\nname: highraven-summary"_L1));

    QFile progress(skillFile(folder, kProgressSkill));
    QVERIFY(progress.open(QIODevice::ReadOnly));
    const QByteArray other = progress.readAll();
    QVERIFY(other.startsWith("---\nname: highraven-progress\n"));
    QVERIFY(!other.contains("link --pr") && !other.contains("%COMMAND%")); // it runs nothing
    for (const QByteArray &one : {text, other}) {
        QVERIFY(one.contains("CronCreate"));
        QVERIFY(one.contains("description: "));
        // At an interval it ends with the work, unless it was told to go on.
        QVERIFY(one.contains("## When the work is done"));
        // The app hides the list of tasks when a report comes, until the list is updated again.
        QVERIFY(one.contains("## When you keep a list of tasks"));
        QVERIFY(one.contains("such as `{\"start\": 2}`"));
        // The app takes away the box of a question when a report comes.
        QVERIFY(one.contains("## When a question of yours is still open"));
        QVERIFY(one.contains("`mcp__ccd_turn__wrap_up`"));
        QVERIFY(one.contains("Also pause the schedule then"));
        // Reports of a wait without a known end would all say the same.
        QVERIFY(one.contains("## When the work can only wait"));
        QVERIFY(one.contains("such as `I will let you know`"));
    }
    QVERIFY(text.contains("`/highraven-summary forever`"));
    QVERIFY(text.contains("`/highraven-summary stop`"));
    // It says so by itself at a milestone, only while it comes at an interval.
    QVERIFY(other.contains("65% · 13/20 · 45m left · every 10m · Accounts page"));
    QVERIFY(other.contains("\nHigh Raven: 65% · 13/20 · 45m left · Accounts page\n"));
    QVERIFY(other.contains("`High Raven: 65% · 45m left after !123 merges · Accounts page`"));
    // The count is of its list of tasks, which it is shown beside, and of nothing else.
    QVERIFY(other.contains("- `13/20`: ") && other.contains("only of the list of tasks"));
    // It asks for the time left, which was mostly left out when it was one more choice.
    QVERIFY(other.contains("- `45m left`: ") && other.contains("send it whenever work is left"));
    // The percentage goes with that time: by steps alone, it stood still through a long one.
    QVERIFY(other.contains("- `65%`: ") && other.contains("by time and not by steps"));
    // The time left is of all the work, so the text says what comes after the current step.
    QVERIFY(other.contains("- `Accounts page`: ") &&
            other.contains("`Accounts page, then 6 more pages`"));
    QVERIFY(other.contains("`desktop tests 120/250, then iOS`"));
    // It may take a quick look for better figures, but stays cheap.
    QVERIFY(other.contains("Keep this cheap") && other.contains("A little effort is fine"));
    QVERIFY(!text.contains("milestone") && !text.contains("every 10m"));
    QVERIFY(other.contains("`/highraven-progress forever`"));
    QVERIFY(other.contains("`/highraven-progress stop`"));
    QCOMPARE(run({u"skill"_s, u"--name"_s, u"highraven-progress"_s}).output.toUtf8(),
             other.trimmed());
    QCOMPARE(run({u"skill"_s, u"--name"_s, u"other"_s}).code, 1);

    QFile opens(skillFile(folder, kOpenSkill));
    QVERIFY(opens.open(QIODevice::ReadOnly));
    const QByteArray third = opens.readAll();
    QVERIFY(third.startsWith("---\nname: highraven-open\n"));
    QVERIFY(third.contains(" open\n```\n"));
    QCOMPARE(third.count('%'), 0);
}

void WatcherCommandsTest::theSkillsCommandLine_data()
{
    QTest::addColumn<QStringList>("words");
    QTest::addColumn<QString>("line");
    QTest::newRow("plain") << QStringList{u"/opt/raven/highraven-collector"_s, u"--data"_s, u"/d"_s}
                           << u"/opt/raven/highraven-collector --data /d"_s;
    QTest::newRow("a space") << QStringList{u"C:/Program Files/raven.exe"_s}
                             << u"'C:/Program Files/raven.exe'"_s;
    QTest::newRow("for the shell")
        << QStringList{u"a$b"_s, u"c;d"_s, QString()} << u"'a$b' 'c;d' ''"_s;
    QTest::newRow("a quote") << QStringList{u"it's"_s} << QString();
}

void WatcherCommandsTest::theSkillsCommandLine()
{
    QFETCH(QStringList, words);
    QFETCH(QString, line);
    QCOMPARE(sharedCommandLine(words).value_or(QString()), line);
}

void WatcherCommandsTest::summaryWithWatcher()
{
    Program watcher(u"highraven-collector"_s, {u"--data"_s, at(u"data"_s), u"run"_s, u"watching"_s},
                    at(u"home"_s));
    watcher.start();
    QVERIFY2(watcher.waitForOutput("running for"), watcher.errorOutput().constData());
    const Said said = run({u"summary"_s, u"--text"_s, u"The cart works."_s}, u"s1"_s);
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QCOMPARE(said.output, u"summary sent"_s);
    // It is in the spool until it is dealt with. Reading the repository and asking git may take
    // 4.5 s of that (SessionQueues::Options), and a busy computer adds its own: with the tests of
    // several branches at once it took more than 15 s. Should it stay, what is left and what
    // Watcher said tell why.
    const auto whatIsLeft = [this, &watcher] {
        QByteArray text = watcher.process().state() == QProcess::Running ? "Watcher runs; "
                                                                         : "Watcher has ended; ";
        text += "left in the spool:";
        for (const Spool::File &file : spooled())
            text += ' ' + QFileInfo(file.path).fileName().toUtf8();
        QFile log(m_paths->dataFolder(App::Watcher) + u"/watcher.log"_s);
        return text + "\nwatcher.log:\n" +
               (log.open(QIODevice::ReadOnly) ? log.readAll() : QByteArray("-"));
    };
    // Not QTRY_*, which would wait twice as long again to say how long was enough: ctest would end
    // the test first, and nothing would be said.
    QVERIFY2(highraven::testing::waitUntil([this] { return spooled().isEmpty(); }, 60s),
             whatIsLeft().constData());
    QVERIFY(watcher.stop());
}

// Watcher was stopped on purpose, so what a session says of itself waits, and Watcher is not
// started.
void WatcherCommandsTest::keepsReportsWithoutWatcher()
{
    QCOMPARE(run({u"stop"_s}).code, 0);
    QVERIFY(run({u"summary"_s, u"--text"_s, u"x"_s}).error.contains("no session"_L1));
    QCOMPARE(spooled().size(), 0);
    Said said =
        run({u"summary"_s, u"--text"_s, u"The cart works;\n tests are in /home/someone/shop"_s},
            u"s1"_s);
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QCOMPARE(said.output, u"summary kept until the collector runs"_s);
    const QList<Spool::File> files = spooled();
    QCOMPARE(files.size(), 1);
    const QByteArray kept = *Spool::read(files.first());
    QVERIFY(kept.contains("tests are in shop"));
    QVERIFY(!kept.contains("someone/shop"));

    said = run({u"link"_s, u"--session"_s, u"s1"_s, u"--pr"_s,
                u"https://github.com/example/shop/pull/3"_s, u"--pr"_s,
                u"https://github.com/example/shop/pull/4"_s});
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QCOMPARE(said.output, u"links to 2 pull requests kept until the collector runs"_s);
    QCOMPARE(spooled().size(), 2);
    // One that was started takes a moment to have its lock.
    QVERIFY(highraven::testing::staysFalse([this] { return isWatcherRunning(); }, 1s));
}

// Also what a session says of itself, which goes the hooks' way.
void WatcherCommandsTest::pausesAndResumes()
{
    QCOMPARE(run({u"pause"_s}).code, 0);
    QVERIFY(run({u"status"_s}).output.contains("tracking is paused"_L1));
    const QStringList summary{u"summary"_s, u"--text"_s, u"Fixing it"_s, u"--session"_s, u"a"_s};
    const Said refused = run(summary);
    QCOMPARE(refused.code, 1);
    QVERIFY2(refused.error.contains("paused"_L1), qPrintable(refused.error));
    QCOMPARE(spooled().size(), 0);
    QCOMPARE(run({u"resume"_s}).code, 0);
    QVERIFY(!run({u"status"_s}).output.contains("paused"_L1));
}

void WatcherCommandsTest::sessionsThatNobodyKnows()
{
    const QStringList session{u"--session"_s, u"s1"_s};
    const QStringList terminal = QStringList{u"terminal"_s} + session;
    const QStringList summarize = QStringList{u"summarize"_s} + session;
    QCOMPARE(run({u"stop"_s}).code, 0);
    for (const QStringList &command : {terminal, summarize}) {
        const Said said = run(command);
        QCOMPARE(said.code, 1);
        QVERIFY2(said.error.contains("does not run"_L1), qPrintable(said.error));
    }

    QCOMPARE(run({u"start"_s}).code, 0);
    Said said = run(terminal);
    QCOMPARE(said.code, 1);
    QVERIFY2(said.error.contains("no such session"_L1), qPrintable(said.error));
    said = run(summarize + QStringList{u"--progress"_s, u"--dry-run"_s});
    QCOMPARE(said.code, 1);
    QVERIFY2(said.error.contains("nothing is known"_L1), qPrintable(said.error));
}

// The UI of this folder is asked, whether a collector runs or not. None is started here.
void WatcherCommandsTest::opensTheSession()
{
    QList<QJsonObject> asked;
    bool knows = true;
    UiChannelServer ui(*m_paths, [&](const QString &, const QJsonObject &request) {
        asked << request;
        return knows;
    });
    QVERIFY2(ui.listen(), qPrintable(ui.errorString()));
    // The UI is in this thread, and answers while the command runs.
    const auto open = [this](const QStringList &options, const QString &session = {}) {
        auto said = std::async(std::launch::async,
                               [&] { return run(QStringList{u"open"_s} + options, session); });
        while (said.wait_for(0s) != std::future_status::ready) // run() has the limit
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents | QEventLoop::AllEvents,
                                            10);
        return said.get();
    };

    Said said = open({}, u"s1"_s);
    QVERIFY2(said.code == 0, qPrintable(said.error));
    QCOMPARE(said.output, u"opened in High Raven"_s);
    QCOMPARE(open({u"--agent"_s, u"codex"_s, u"--session"_s, u"t1"_s}).code, 0);
    QCOMPARE(asked.size(), 2);
    QCOMPARE(asked[0].value("do"_L1), "openSession"_L1);
    QCOMPARE(asked[0].value("id"_L1), "claude:s1"_L1);
    QCOMPARE(asked[1].value("id"_L1), "codex:t1"_L1);

    said = open({});
    QCOMPARE(said.code, 1);
    QVERIFY2(said.error.contains("--session"_L1), qPrintable(said.error));
    QCOMPARE(asked.size(), 2);

    knows = false;
    said = open({}, u"s1"_s);
    QCOMPARE(said.code, 1);
    QCOMPARE(said.output, QString());
    QVERIFY(!isWatcherRunning());
}

QTEST_GUILESS_MAIN(WatcherCommandsTest)
#include "tst_watchercommands.moc"
