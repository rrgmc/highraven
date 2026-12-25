// A day of several sessions through the real programs: the hook, Watcher and the collector, with
// all that can happen to them meanwhile. No event may be lost or counted twice, and every session
// must end in the state that its agent left it in.
#include "forge/FakeGitHub.h"
#include "paired/CollectorWatch.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/AppPaths.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "protocol/Json.h"
#include "support/AskCollector.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h"
#include "watcher/Spool.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUuid>

#include <algorithm>
#include <map>
#include <memory>
#include <vector>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QHash<QString, QString> kTypes{{u"SessionStart"_s, u"session.start"_s},
                                     {u"UserPromptSubmit"_s, u"turn.start"_s},
                                     {u"PermissionRequest"_s, u"input.required"_s},
                                     {u"PostToolUse"_s, u"tool.end"_s},
                                     {u"Stop"_s, u"turn.end"_s},
                                     {u"StopFailure"_s, u"turn.error"_s},
                                     {u"SubagentStart"_s, u"subagent.start"_s},
                                     {u"SubagentStop"_s, u"subagent.end"_s},
                                     {u"SessionEnd"_s, u"session.end"_s}};

QJsonObject tool(const QString &name, const QJsonObject &input = {}, const QString &subagent = {})
{
    QJsonObject json{{"tool_name"_L1, name}, {"tool_input"_L1, input}};
    if (!subagent.isEmpty())
        json.insert("agent_id"_L1, subagent);
    return json;
}

QJsonObject reply(const QString &text)
{
    return {{"last_assistant_message"_L1, text}};
}

// In ms, for what a hook said to arrive. On a busy computer the hook cannot wait for Watcher and
// leaves its event in the spool, where Watcher looks every 30 s.
constexpr int kArrives = 60000;

} // namespace

class ScriptedDayTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup() { m_failed = m_failed || QTest::currentTestFailed(); }
    void cleanupTestCase();

    // In this order, each going on with the sessions of the one before.
    void theFirstHookStartsWatcher();
    void sessionsAtWork();
    void aCrowd();
    void onHoldUntilMyNextPrompt();
    void priorityUntilItsTurnFinished();
    void ongoingAfterAMerge();
    void theTrayTakesOver();
    void theCollectorGoesAway();
    void watcherIsKilled();
    void theCollectorComesBack();
    void watcherIsStopped();
    void theMachineSleeps();
    void everyEventOnce();

private:
    QString at(const QString &path) const { return m_folder.filePath(path); }
    std::unique_ptr<Program> hookFor(const QString &name) const;
    QByteArray inputOf(const QString &name, const QString &session, QJsonObject input);
    // One hook, from its start to its end.
    void hook(const QString &session, const QString &name, const QJsonObject &input = {});
    std::unique_ptr<Program> watcherCommand(const QString &command) const;
    void tellWatcher(const QString &command) const; // which must work
    void startCollector();
    void stopCollector();
    bool isWatcherRunning() const;
    QJsonObject watcherStatus() const
    {
        return askProgram(*m_paths, App::Watcher, {{"do"_L1, "status"_L1}}, 2s)
            .value_or(QJsonObject());
    }
    // What waits between the hooks and the collector: empty when nothing does. An event that was
    // answered a moment ago can be in none of these places yet, so first wait for what it changes.
    QString unsent() const;
    // Whether the spool has this event of a session.
    bool isSpooled(const QString &session, const QString &name) const;
    QJsonObject session(const QString &id);

    bool m_failed = false;
    TestFolder m_folder{u"data"_s};
    std::unique_ptr<AppPaths> m_paths;
    std::unique_ptr<Program> m_collector;
    std::unique_ptr<Program> m_tray;           // until it is killed
    std::map<QString, QStringList> m_expected; // by session, the types in their order
};

void ScriptedDayTest::initTestCase()
{
    m_paths = std::make_unique<AppPaths>(at(u"data"_s));
    QVERIFY(QDir().mkpath(at(u"home"_s)));
    QVERIFY(QDir().mkpath(at(u"shop/.git"_s)));
    const auto write = [](const QString &file, const QByteArray &text) {
        return ensurePrivateFolder(QFileInfo(file).path()) && writePrivateFile(file, text);
    };
    QVERIFY(write(m_paths->configFile(App::Watcher),
                  QJsonDocument(QJsonObject{{"machine"_L1, "laptop"_L1},
                                            {"heartbeat_seconds"_L1, 0}}) // so that all are sent
                      .toJson()));

    // Or what a hook starts would store the board too, which the test starts and stops itself.
    QVERIFY(write(m_paths->configFile(App::Collector), R"({"role": "off"})"));
    // Paired on an earlier day, by itself, as they share a computer: without a collector, events
    // are for nobody.
    QVERIFY(useSystemTls());
    startCollector();
    CollectorWatch watch(*m_paths, TokenKind::Watcher);
    QString error;
    QVERIFY2(watch.start(&error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(watch.current() && watch.current()->isAnswering(), 30000);
    stopCollector();
}

void ScriptedDayTest::init()
{
    if (m_failed)
        QSKIP("what comes before it failed");
}

void ScriptedDayTest::cleanupTestCase()
{
    // The one that a hook or `start` started is nobody's child.
    if (isWatcherRunning()) {
        watcherCommand(u"stop"_s)->run();
        if (isWatcherRunning())
            killProcess(watcherStatus().value("pid"_L1).toInteger());
    }
    m_tray.reset();
    m_collector.reset();
    QVERIFY2(!isWatcherRunning(), "a Watcher was left running");
    if (m_failed) {
        QFile log(m_paths->dataFolder(App::Watcher) + u"/watcher.log"_s);
        if (log.open(QIODevice::ReadOnly))
            qInfo("%s", log.readAll().constData());
    }
}

std::unique_ptr<Program> ScriptedDayTest::hookFor(const QString &name) const
{
    QStringList arguments{u"--data"_s, at(u"data"_s), u"--agent"_s, u"claude"_s};
    if (name == "SessionEnd"_L1)
        arguments.append(u"--spool-first"_s);
    auto hook = std::make_unique<Program>(u"highraven-hook"_s, arguments, at(u"home"_s));
    QProcessEnvironment environment = hook->process().processEnvironment();
    for (const QString &variable : environment.keys()) { // of a session that runs this test
        if (variable.startsWith("CLAUDE"_L1) || variable.startsWith("HIGHRAVEN"_L1))
            environment.remove(variable);
    }
    hook->process().setProcessEnvironment(environment);
    return hook;
}

QByteArray ScriptedDayTest::inputOf(const QString &name, const QString &session, QJsonObject input)
{
    m_expected[session].append(kTypes.value(name));
    input.insert("hook_event_name"_L1, name);
    input.insert("session_id"_L1, session);
    if (!input.contains("cwd"_L1))
        input.insert("cwd"_L1, at(u"shop"_s));
    return QJsonDocument(input).toJson(QJsonDocument::Compact);
}

void ScriptedDayTest::hook(const QString &session, const QString &name, const QJsonObject &input)
{
    const auto hook = hookFor(name);
    QVERIFY2(hook->run(inputOf(name, session, input)), qPrintable(hook->process().errorString()));
    QCOMPARE(hook->process().exitCode(), 0);
    QCOMPARE(hook->output(), QByteArray());
}

std::unique_ptr<Program> ScriptedDayTest::watcherCommand(const QString &command) const
{
    return std::make_unique<Program>(
        u"highraven-collector"_s, QStringList{u"--data"_s, at(u"data"_s), command, u"watching"_s},
        at(u"home"_s));
}

void ScriptedDayTest::tellWatcher(const QString &command) const
{
    const auto watcher = watcherCommand(command);
    QVERIFY(watcher->run());
    QVERIFY2(watcher->process().exitCode() == 0, watcher->errorOutput().constData());
}

void ScriptedDayTest::startCollector()
{
    m_collector = std::make_unique<Program>(
        u"highraven-collector"_s, QStringList{u"--data"_s, at(u"data"_s), u"run"_s, u"storing"_s},
        at(u"home"_s));
    m_collector->start();
    QVERIFY2(m_collector->waitForOutput("running for"), m_collector->errorOutput().constData());
}

void ScriptedDayTest::stopCollector()
{
    QVERIFY(m_collector->stop());
    QCOMPARE(m_collector->process().exitCode(), 0);
    m_collector.reset();
}

bool ScriptedDayTest::isWatcherRunning() const
{
    InstanceLock lock(*m_paths, App::Watcher);
    return lock.take() == InstanceLock::Result::AlreadyRunning;
}

QString ScriptedDayTest::unsent() const
{
    const QJsonObject status = watcherStatus();
    if (status.isEmpty())
        return u"no answer from Watcher"_s;
    const int inHand = status["in_hand"_L1].toInt();
    const int queued = status["collectors"_L1][0]["queued"_L1].toInt(-1);
    const qsizetype spooled = Spool(*m_paths).files().size();
    if (inHand == 0 && queued == 0 && spooled == 0)
        return {};
    return u"%1 in hand, %2 queued, %3 in the spool"_s.arg(inHand).arg(queued).arg(spooled);
}

bool ScriptedDayTest::isSpooled(const QString &session, const QString &name) const
{
    const QList<Spool::File> files = Spool(*m_paths).files();
    return std::any_of(files.begin(), files.end(), [&](const Spool::File &file) {
        const auto event = HandOver::fromJson(Spool::read(file).value_or(QByteArray()));
        return event && event->input["session_id"_L1] == session &&
               event->input["hook_event_name"_L1] == name;
    });
}

QJsonObject ScriptedDayTest::session(const QString &id)
{
    return testing::askCollector(*m_paths, "GET", "/sessions/claude:" + id.toUtf8())
        .json()
        .value_or(QJsonObject());
}

// Nothing runs yet. The first event waits in the spool, and brings Watcher up.
void ScriptedDayTest::theFirstHookStartsWatcher()
{
    QVERIFY(!isWatcherRunning());
    hook(u"shop"_s, u"SessionStart"_s, {{"source"_L1, "startup"_L1}});
    QTRY_VERIFY_WITH_TIMEOUT(!watcherStatus().isEmpty(), 30000);
    hook(u"shop"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix the cart"_L1}});
    // The collector comes later, as after a logon.
    startCollector();
    QTRY_COMPARE_WITH_TIMEOUT(session(u"shop"_s)["state"_L1].toString(), u"working"_s, kArrives);
    const QJsonObject shop = session(u"shop"_s);
    QCOMPARE(shop["title"_L1].toString(), u"Fix the cart"_s);
    QCOMPARE(shop["project"_L1].toString(), u"shop"_s);
    QCOMPARE(shop["machine"_L1].toString(), u"laptop"_s);
    QVERIFY(!shop["account_id"_L1].toString().isEmpty());
    QCOMPARE(shop["account_place"_L1].toString(), u"~/.claude"_s);
    QVERIFY(!shop.contains("account"_L1)); // nobody has named it
}

void ScriptedDayTest::sessionsAtWork()
{
    hook(u"question"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, "Build it"_L1}});
    hook(u"shop"_s, u"PostToolUse"_s, tool(u"Read"_s));
    hook(u"waits-on-ci"_s, u"UserPromptSubmit"_s);
    hook(u"shop"_s, u"SubagentStart"_s, {{"agent_id"_L1, "a1"_L1}, {"agent_type"_L1, "x"_L1}});
    hook(u"fails"_s, u"UserPromptSubmit"_s);
    hook(u"shop"_s, u"PermissionRequest"_s, tool(u"Bash"_s, {}, u"a1"_s));
    QTRY_COMPARE_WITH_TIMEOUT(session(u"shop"_s)["state"_L1].toString(), u"needs_input"_s,
                              kArrives);
    hook(u"shop"_s, u"PostToolUse"_s, tool(u"Bash"_s, {}, u"a1"_s));
    hook(u"shop"_s, u"SubagentStop"_s, {{"agent_id"_L1, "a1"_L1}});
    hook(u"question"_s, u"Stop"_s, reply(u"It builds. Shall I merge it?"_s));
    hook(u"waits-on-ci"_s, u"PostToolUse"_s,
         tool(u"mcp__ccd_pr__set_auto_merge"_s,
              {{"url"_L1, "https://github.com/example/shop/pull/3"_L1}, {"enabled"_L1, true}}));
    hook(u"waits-on-ci"_s, u"Stop"_s, reply(u"It merges once CI passes."_s));
    hook(u"fails"_s, u"StopFailure"_s);
    hook(u"ends"_s, u"SessionStart"_s, {{"source"_L1, "startup"_L1}});
    hook(u"ends"_s, u"UserPromptSubmit"_s);
    hook(u"shop"_s, u"Stop"_s, reply(u"The cart works."_s));
    QTRY_COMPARE_WITH_TIMEOUT(session(u"shop"_s)["state"_L1].toString(), u"finished"_s, kArrives);

    // M20: a turn that leaves a subagent and a command running is at work until both end and the
    // agent goes on by itself.
    const QJsonObject subagent{{"id"_L1, "c1"_L1},
                               {"type"_L1, "subagent"_L1},
                               {"status"_L1, "running"_L1},
                               {"agent_type"_L1, "x"_L1}};
    const QJsonObject command{{"id"_L1, "b1"_L1},
                              {"type"_L1, "shell"_L1},
                              {"status"_L1, "running"_L1},
                              {"command"_L1, "sleep 300"_L1},
                              {"description"_L1, "a long wait"_L1}};
    hook(u"leaves-work"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, "Look around"_L1}});
    hook(u"leaves-work"_s, u"SubagentStart"_s,
         {{"agent_id"_L1, "c1"_L1}, {"agent_type"_L1, "x"_L1}});
    QJsonObject leaves = reply(u"Both run."_s);
    leaves.insert("background_tasks"_L1, QJsonArray{subagent, command});
    hook(u"leaves-work"_s, u"Stop"_s, leaves);
    QTRY_COMPARE_WITH_TIMEOUT(session(u"leaves-work"_s)["state"_L1].toString(), u"background"_s,
                              kArrives);
    QCOMPARE(session(u"leaves-work"_s)["subagents"_L1].toInt(), 1);
    QVERIFY(session(u"leaves-work"_s)["background"_L1].toBool());
    QCOMPARE(session(u"leaves-work"_s)["status"_L1]["kind"_L1].toString(), u"working"_s);
    hook(u"leaves-work"_s, u"SubagentStop"_s, {{"agent_id"_L1, "c1"_L1}});
    QTRY_COMPARE_WITH_TIMEOUT(session(u"leaves-work"_s)["subagents"_L1].toInt(), 0, kArrives);
    QCOMPARE(session(u"leaves-work"_s)["state"_L1].toString(), u"background"_s); // the command
    // It ends, and the agent goes on by itself.
    hook(u"leaves-work"_s, u"UserPromptSubmit"_s,
         {{"prompt"_L1, "<task-notification>\n<task-id>b1</task-id>"_L1}});
    QTRY_COMPARE_WITH_TIMEOUT(session(u"leaves-work"_s)["state"_L1].toString(), u"working"_s,
                              kArrives);
    QCOMPARE(session(u"leaves-work"_s)["title"_L1].toString(), u"Look around"_s);
    // It is the last prompt, and mine is still the first one.
    QVERIFY(timeAt(session(u"leaves-work"_s), "my_prompt_at"_L1) <
            timeAt(session(u"leaves-work"_s), "last_prompt_at"_L1));
    QJsonObject done = reply(u"Both are done."_s);
    done.insert("background_tasks"_L1, QJsonArray());
    hook(u"leaves-work"_s, u"Stop"_s, done);
    QTRY_COMPARE_WITH_TIMEOUT(session(u"leaves-work"_s)["state"_L1].toString(), u"finished"_s,
                              kArrives);

    // The hook of a tool's end is overtaken by that of the turn's end.
    hook(u"overtaken"_s, u"UserPromptSubmit"_s);
    const auto late = hookFor(u"PostToolUse"_s);
    late->start();
    QVERIFY(late->process().waitForStarted());
    const QByteArray wrapUp =
        inputOf(u"PostToolUse"_s, u"overtaken"_s,
                tool(u"mcp__ccd_turn__wrap_up"_s, {{"ask"_L1, "Which color?"_L1}}));
    hook(u"overtaken"_s, u"Stop"_s, reply(u"There are two."_s));
    late->process().write(wrapUp);
    late->process().closeWriteChannel();
    QVERIFY(late->process().waitForFinished());
}

// Many sessions at the same moment.
void ScriptedDayTest::aCrowd()
{
    std::vector<std::unique_ptr<Program>> hooks;
    for (int i = 0; i < 20; ++i) {
        hooks.push_back(hookFor(u"UserPromptSubmit"_s));
        hooks.back()->start();
    }
    for (int i = 0; i < 20; ++i) {
        QProcess &process = hooks[size_t(i)]->process();
        process.write(inputOf(u"UserPromptSubmit"_s, u"crowd-%1"_s.arg(i), {}));
        process.closeWriteChannel();
    }
    for (const auto &hook : hooks) {
        QVERIFY(hook->process().state() == QProcess::NotRunning ||
                hook->process().waitForFinished());
        QCOMPARE(hook->process().exitCode(), 0);
    }
    QTRY_COMPARE_WITH_TIMEOUT(unsent(), QString(), kArrives);
}

// Only a prompt of mine ends it, which Watcher tells from those that the agent gives itself.
void ScriptedDayTest::onHoldUntilMyNextPrompt()
{
    const auto level = [this] { return session(u"held"_s)["attention"_L1]["level"_L1].toString(); };
    const auto isIn = [this](const QString &state) {
        return session(u"held"_s)["state"_L1].toString() == state;
    };
    hook(u"held"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, "Ask the vendor"_L1}});
    hook(u"held"_s, u"Stop"_s, reply(u"I wrote to them. Shall I wait?"_s));
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"needs_input"_s), kArrives);
    const PinnedAnswer answer =
        testing::askCollector(*m_paths, "PUT", "/sessions/claude:held/attention",
                              {{"level"_L1, "on_hold"_L1}, {"note"_L1, "The vendor"_L1}});
    QCOMPARE(answer.status, 204);
    QCOMPARE(level(), u"on_hold"_s);
    QCOMPARE(session(u"held"_s)["status"_L1]["kind"_L1].toString(), u"set_aside"_s);

    // It is stored.
    stopCollector();
    startCollector();
    QCOMPARE(level(), u"on_hold"_s);
    QCOMPARE(session(u"held"_s)["attention"_L1]["note"_L1].toString(), u"The vendor"_s);

    hook(u"held"_s, u"UserPromptSubmit"_s,
         {{"prompt"_L1, "<task-notification>\n<task-id>b1</task-id>\n</task-notification>"_L1}});
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"working"_s), kArrives);
    QCOMPARE(level(), u"on_hold"_s);
    hook(u"held"_s, u"Stop"_s, reply(u"They answered."_s));
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"finished"_s), kArrives);
    hook(u"held"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, "Then go on"_L1}});
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"working"_s), kArrives);
    QCOMPARE(level(), QString());
    hook(u"held"_s, u"Stop"_s, reply(u"It works."_s));
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"finished"_s), kArrives);
    QTRY_COMPARE_WITH_TIMEOUT(unsent(), QString(), kArrives);
}

// It tells once that the turn finished, also when the collector restarts in between.
void ScriptedDayTest::priorityUntilItsTurnFinished()
{
    const auto ask = [this](const QByteArray &method, const QByteArray &path,
                            const QJsonObject &body = {}) {
        return testing::askCollector(*m_paths, method, path, body);
    };
    const auto level = [this] {
        return session(u"awaited"_s)["attention"_L1]["level"_L1].toString();
    };
    const auto isIn = [this](const QString &state) {
        return session(u"awaited"_s)["state"_L1].toString() == state;
    };
    const auto told = [&ask] {
        int count = 0;
        const QJsonArray notices =
            ask("GET", "/notices?since=0").json().value_or(QJsonObject())["notices"_L1].toArray();
        for (const auto &notice : notices) {
            if (notice["kind"_L1] == "turn_finished"_L1 &&
                notice["session"_L1] == "claude:awaited"_L1)
                ++count;
        }
        return count;
    };
    // How long a wait is left alone.
    const auto setAfter = [&ask](const QString &after) {
        QCOMPARE(ask("PUT", "/settings", {{"notify"_L1, QJsonObject{{"after"_L1, after}}}}).status,
                 200);
    };
    setAfter(u"10m"_s);
    hook(u"awaited"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, "Build the release"_L1}});
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"working"_s), kArrives);
    QCOMPARE(ask("PUT", "/sessions/claude:awaited/attention", {{"level"_L1, "priority"_L1}}).status,
             204);
    hook(u"awaited"_s, u"Stop"_s, reply(u"It is built."_s));
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"finished"_s), kArrives);

    stopCollector();
    startCollector();
    QCOMPARE(level(), u"priority"_s);
    QCOMPARE(told(), 0);
    setAfter(u"1s"_s);
    QTRY_COMPARE_WITH_TIMEOUT(told(), 1, kArrives);
    QCOMPARE(level(), QString());

    stopCollector();
    startCollector();
    QCOMPARE(level(), QString());
    hook(u"awaited"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, "And publish it"_L1}});
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"working"_s), kArrives);
    hook(u"awaited"_s, u"Stop"_s, reply(u"It is out."_s));
    QTRY_VERIFY_WITH_TIMEOUT(isIn(u"finished"_s), kArrives);
    QCOMPARE(told(), 1);
    setAfter(u"15s"_s);
}

// Its pull request was merged on the forge, which is news until I prompt it again.
void ScriptedDayTest::ongoingAfterAMerge()
{
    testing::FakeGitHub::Pull pull;
    pull.title = u"Paint the shed"_s;
    pull.state = u"MERGED"_s;
    pull.headBranch = u"paint"_s;
    pull.headSha = QString(40, u'a');
    testing::FakeGitHub::Repository shed;
    shed.pulls.insert(5, pull);
    testing::FakeGitHub gitHub;
    gitHub.tokens.insert("SECRET-1", {});
    gitHub.repositories.insert(u"garden/shed"_s, shed);
    const auto status = [this] { return session(u"ongoing"_s)["status"_L1]["kind"_L1].toString(); };
    const auto isReady = [this] {
        return session(u"ongoing"_s)["state"_L1].toString() == "finished"_L1;
    };
    const auto ask = [this](const QByteArray &method, const QByteArray &path,
                            const QJsonObject &body) {
        return testing::askCollector(*m_paths, method, path, body);
    };
    // One turn, until it has arrived.
    const auto turn = [&](const QString &prompt) {
        hook(u"ongoing"_s, u"UserPromptSubmit"_s, {{"prompt"_L1, prompt}});
        QTRY_VERIFY_WITH_TIMEOUT(!isReady(), kArrives);
        hook(u"ongoing"_s, u"PostToolUse"_s,
             {{"tool_name"_L1, "Bash"_L1},
              {"tool_input"_L1, QJsonObject{{"command"_L1, "gh pr create"_L1}}},
              {"tool_response"_L1, "https://github.com/garden/shed/pull/5\n"_L1}});
        hook(u"ongoing"_s, u"Stop"_s, reply(u"It is painted."_s));
        QTRY_VERIFY_WITH_TIMEOUT(isReady(), kArrives);
    };

    turn(u"Paint the shed"_s);
    if (QTest::currentTestFailed())
        return;
    const QByteArray switches = "/sessions/claude:ongoing/switches";
    QCOMPARE(ask("PUT", switches, {{"ongoing"_L1, true}}).status, 204);
    gitHub.repositories[u"garden/shed"_s].pulls[5].mergedAt =
        Time(std::chrono::milliseconds(QDateTime::currentMSecsSinceEpoch()));
    const PinnedAnswer added = ask("POST", "/forges/tokens",
                                   {{"host"_L1, "github.com"_L1},
                                    {"kind"_L1, "github"_L1},
                                    {"owners"_L1, QJsonArray{"garden"_L1}},
                                    {"api"_L1, gitHub.address()},
                                    {"token"_L1, "SECRET-1"_L1}});
    QCOMPARE(added.status, 201);
    QTRY_COMPARE_WITH_TIMEOUT(status(), u"merged"_s, kArrives);

    turn(u"<task-notification>\n<task-id>b1</task-id>\n</task-notification>"_s);
    QCOMPARE(status(), u"merged"_s);
    turn(u"And now the fence"_s);
    QCOMPARE(status(), u"idle"_s);
    // It is stored, with when the collector found the merge.
    stopCollector();
    startCollector();
    QCOMPARE(session(u"ongoing"_s)["switches"_L1].toArray(), QJsonArray{u"ongoing"_s});
    QCOMPARE(status(), u"idle"_s);
    QCOMPARE(ask("PUT", switches, {{"ongoing"_L1, false}}).status, 204);
    QCOMPARE(status(), u"merged"_s);

    // The forge ends with this function.
    const PinnedAnswer tokens = ask("GET", "/forges/tokens", {});
    const QString id = tokens.json().value_or(QJsonObject())["tokens"_L1][0]["id"_L1].toString();
    QCOMPARE(ask("DELETE", "/forges/tokens/" + id.toUtf8(), {}).status, 200);
    QTRY_COMPARE_WITH_TIMEOUT(unsent(), QString(), kArrives);
}

// The version with an icon comes while hooks go on, and a turn's end is in the headless one's
// hands.
void ScriptedDayTest::theTrayTakesOver()
{
    std::unique_ptr<Program> first;
    if (watcherStatus()["tray"_L1].toBool()) { // on macOS hooks start that one by themselves
        tellWatcher(u"stop"_s);
        first = watcherCommand(u"run"_s);
        first->start();
        QVERIFY2(first->waitForOutput("running for"), first->errorOutput().constData());
    }
    QCOMPARE(watcherStatus()["tray"_L1], QJsonValue(false));
    const qint64 headless = watcherStatus()["pid"_L1].toInteger();
    hook(u"goes-on"_s, u"UserPromptSubmit"_s);
    hook(u"taken-over"_s, u"UserPromptSubmit"_s);
    hook(u"taken-over"_s, u"Stop"_s, reply(u"Done."_s));
    m_tray = std::make_unique<Program>(u"highraven-collector-tray"_s,
                                       QStringList{u"--data"_s, at(u"data"_s)}, at(u"home"_s));
    m_tray->start();
    // Through the whole change, so some find neither of the two.
    const QDeadlineTimer deadline(30s);
    while (!m_tray->output().contains("running for") && !deadline.hasExpired()) {
        hook(u"goes-on"_s, u"PostToolUse"_s, tool(u"Read"_s));
        m_tray->process().waitForReadyRead(0); // QProcess only reads while somebody waits
    }
    QVERIFY2(m_tray->waitForOutput("running for"), m_tray->errorOutput().constData());
    const QJsonObject status = watcherStatus();
    QCOMPARE(status["pid"_L1].toInteger(), m_tray->process().processId());
    QVERIFY(status["pid"_L1].toInteger() != headless);
    QCOMPARE(status["tray"_L1], QJsonValue(true));
    hook(u"goes-on"_s, u"Stop"_s, reply(u"Done."_s));
    QTRY_COMPARE_WITH_TIMEOUT(session(u"goes-on"_s)["state"_L1].toString(), u"finished"_s,
                              kArrives);
    QTRY_COMPARE_WITH_TIMEOUT(unsent(), QString(), kArrives);
}

void ScriptedDayTest::theCollectorGoesAway()
{
    stopCollector();
    hook(u"ends"_s, u"Stop"_s, reply(u"Nothing to do."_s));
    hook(u"asks"_s, u"UserPromptSubmit"_s);
    hook(u"asks"_s, u"PermissionRequest"_s,
         tool(u"AskUserQuestion"_s,
              {{"questions"_L1, QJsonArray{QJsonObject{{"question"_L1, "Blue or red?"_L1}}}}}));
    hook(u"cut-off"_s, u"UserPromptSubmit"_s);
    hook(u"helped"_s, u"UserPromptSubmit"_s);
    hook(u"helped"_s, u"SubagentStart"_s, {{"agent_id"_L1, "b1"_L1}});
    hook(u"helped"_s, u"Stop"_s, reply(u"A helper goes on."_s));
    QTRY_VERIFY_WITH_TIMEOUT(watcherStatus()["collectors"_L1][0]["queued"_L1].toInt() >= 7,
                             kArrives);
}

// In the middle of its work. The next hook brings it back.
void ScriptedDayTest::watcherIsKilled()
{
    const qint64 first = watcherStatus()["pid"_L1].toInteger();
    // While it holds a turn's end, which it answered for. What takes it long is in the spool then,
    // but not before 20 ms, and the file of another session's event says nothing of this one. It
    // holds it for 300 ms, and a hook can take as long to end: so look from the hook's start, and
    // do not look again once it was seen.
    const auto end = hookFor(u"Stop"_s);
    end->start();
    QVERIFY(end->process().waitForStarted());
    end->process().write(inputOf(u"Stop"_s, u"cut-off"_s, reply(u"Done."_s)));
    end->process().closeWriteChannel();
    bool wasHeld = false;
    QTRY_VERIFY(wasHeld = wasHeld || isSpooled(u"cut-off"_s, u"Stop"_s));
    QVERIFY(killProcess(first));
    QVERIFY(end->process().state() == QProcess::NotRunning || end->process().waitForFinished());
    QCOMPARE(end->process().exitCode(), 0);
    m_tray.reset();
    QTRY_VERIFY(!isWatcherRunning());
    // Hooks start it once a minute at most. That minute is over.
    QVERIFY(QFile::remove(m_paths->spoolFolder() + u"/started"_s));
    hook(u"cut-off"_s, u"UserPromptSubmit"_s);
    hook(u"ends"_s, u"SessionEnd"_s, {{"reason"_L1, "other"_L1}});
    QTRY_VERIFY_WITH_TIMEOUT(!watcherStatus().isEmpty(), 30000);
    QVERIFY(watcherStatus()["pid"_L1].toInteger() != first);
    hook(u"helped"_s, u"SubagentStop"_s, {{"agent_id"_L1, "b1"_L1}});
}

void ScriptedDayTest::theCollectorComesBack()
{
    startCollector();
    QTRY_COMPARE_WITH_TIMEOUT(unsent(), QString(), kArrives);
    QCOMPARE(session(u"ends"_s)["state"_L1].toString(), u"ended"_s);
    QCOMPARE(session(u"helped"_s)["state"_L1].toString(), u"finished"_s);
}

// On purpose, so the hooks keep their events and leave it alone.
void ScriptedDayTest::watcherIsStopped()
{
    tellWatcher(u"stop"_s);
    hook(u"cut-off"_s, u"PostToolUse"_s, tool(u"Edit"_s));
    QVERIFY(!isWatcherRunning());
    QCOMPARE(Spool(*m_paths).files().size(), 1);
}

// Events from before it wait, and everything stops between two moments.
void ScriptedDayTest::theMachineSleeps()
{
    const QDateTime before = QDateTime::currentDateTimeUtc().addSecs(-9 * 3600);
    int minute = 0;
    for (const QString &name : {u"SessionStart"_s, u"UserPromptSubmit"_s, u"PostToolUse"_s}) {
        HandOver event;
        event.id = QUuid::createUuid().toString(QUuid::Id128);
        event.at = before.addSecs(60 * ++minute);
        event.agent = u"claude"_s;
        event.input = QJsonDocument::fromJson(inputOf(name, u"sleeps"_s, {})).object();
        QVERIFY(Spool(*m_paths).write(event, nullptr));
    }
    tellWatcher(u"start"_s);
    hook(u"sleeps"_s, u"PostToolUse"_s, tool(u"Bash"_s));
    const qint64 id = watcherStatus()["pid"_L1].toInteger();
    const auto lastEvent = [this] {
        return QDateTime::fromString(session(u"sleeps"_s)["last_event_at"_L1].toString(),
                                     Qt::ISODateWithMs);
    };
    QTRY_VERIFY_WITH_TIMEOUT(lastEvent() > before.addSecs(3600), kArrives); // the one of now
    QTRY_COMPARE_WITH_TIMEOUT(unsent(), QString(), kArrives);

    // It holds its lock and its port, but answers nobody, so a hook keeps its event after all. The
    // question reaches Watcher too, once it goes on: the same event by both ways.
    QVERIFY(freezeProcess(id));
    hook(u"sleeps"_s, u"PostToolUse"_s, tool(u"Write"_s));
    hook(u"sleeps"_s, u"Stop"_s, reply(u"Good morning."_s));
    QCOMPARE(Spool(*m_paths).files().size(), 2);
    QVERIFY(resumeProcess(id));
    QTRY_COMPARE_WITH_TIMEOUT(unsent(), QString(), kArrives);
}

void ScriptedDayTest::everyEventOnce()
{
    const QHash<QString, QString> states{{u"shop"_s, u"finished"_s},
                                         {u"question"_s, u"needs_input"_s},
                                         {u"waits-on-ci"_s, u"background"_s},
                                         {u"fails"_s, u"error"_s},
                                         {u"ends"_s, u"ended"_s},
                                         {u"overtaken"_s, u"needs_input"_s},
                                         {u"asks"_s, u"needs_input"_s},
                                         {u"goes-on"_s, u"finished"_s},
                                         {u"taken-over"_s, u"finished"_s},
                                         {u"helped"_s, u"finished"_s},
                                         {u"cut-off"_s, u"working"_s},
                                         {u"sleeps"_s, u"finished"_s},
                                         {u"held"_s, u"finished"_s},
                                         {u"ongoing"_s, u"finished"_s},
                                         {u"crowd-7"_s, u"working"_s}};
    for (auto state = states.begin(); state != states.end(); ++state)
        QVERIFY2(session(state.key())["state"_L1] == state.value(),
                 qPrintable(state.key() + u" is "_s + session(state.key())["state"_L1].toString()));
    QCOMPARE(session(u"question"_s)["needs"_L1]["message"_L1].toString(), u"Shall I merge it?"_s);
    QCOMPARE(session(u"overtaken"_s)["needs"_L1]["message"_L1].toString(), u"Which color?"_s);
    QCOMPARE(session(u"asks"_s)["needs"_L1]["message"_L1].toString(), u"Blue or red?"_s);
    QCOMPARE(session(u"waits-on-ci"_s)["wait_pr"_L1].toString(),
             u"https://github.com/example/shop/pull/3"_s);

    const QJsonObject collector = watcherStatus()["collectors"_L1][0].toObject();
    QCOMPARE(collector["refused"_L1].toInt(-1), 0);
    QCOMPARE(collector["dropped"_L1].toInt(-1), 0);
    tellWatcher(u"stop"_s);
    QVERIFY(!isWatcherRunning());
    stopCollector();

    std::map<QString, QStringList> logged;
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s);
        database.setDatabaseName(m_paths->dataFolder(App::Collector) + u"/collector.db"_s);
        database.setConnectOptions(u"QSQLITE_OPEN_READONLY"_s);
        QVERIFY(database.open());
        QSqlQuery query(database);
        QVERIFY(query.exec(u"SELECT session_id, type FROM events ORDER BY time, number"_s));
        while (query.next())
            logged[query.value(0).toString().section(u':', 1)].append(query.value(1).toString());
        database.close();
    }
    QSqlDatabase::removeDatabase(QString::fromLatin1(QSqlDatabase::defaultConnection));
    for (const auto &[id, types] : m_expected)
        QCOMPARE(logged[id].join(u' '), types.join(u' '));
    QCOMPARE(logged.size(), m_expected.size());
}

QTEST_GUILESS_MAIN(ScriptedDayTest)
#include "tst_scriptedday.moc"
