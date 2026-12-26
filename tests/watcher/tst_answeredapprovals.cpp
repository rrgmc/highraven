// The approvals that I gave, which no hook tells, with a program in the place of claude.
#include "QueueFixture.h"
#include "collector/SessionTimeline.h"
#include "support/TestGuard.h"
#include "support/Wait.h"
#include "watcher/Agent.h"
#include "watcher/AnsweredApprovals.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/ClaudeMod.h"
#include "watcher/SessionQueues.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

class AnsweredApprovalsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void readsTheList();
    void readsNoOtherAnswer_data();
    void readsNoOtherAnswer();
    void worksAgainOnceApproved();
    void aReminderIsTheSameWait_data();
    void aReminderIsTheSameWait();
    void betweenTwoApprovals();
    void neverSeenToWait();
    void aDeclinedOne();
    void theHookComesFirst();
    void asksOnlyDuringAnApproval_data();
    void asksOnlyDuringAnApproval();
    void aListThatCannotBeRead();
    void asksForTheSessionsFolder();
    void theSessionSaysIt_data();
    void theSessionSaysIt();
    void betweenTwoThatItSays();
    void whereNobodyMayAsk();
    void whatItSaidGotLost();
    void whatItSaidBefore();

private:
    void watch(AnsweredApprovals::Options options = {});
    void take(int second, const char *name, QJsonObject input = {}, const QString &folder = {})
    {
        HandOver event = hook(second, QString::fromLatin1(name), std::move(input), u"s1"_s,
                              kMorning.addSecs(second));
        event.configDir = folder;
        m_queues->take(event);
    }
    // What our mod in the session says.
    void tell(int second, const char *status)
    {
        take(second, "HighRavenState", {{"status"_L1, QLatin1StringView(status)}});
    }
    void ask(const QJsonObject &more = {})
    {
        QJsonObject input = more;
        input.insert("tool_name"_L1, "Bash"_L1);
        take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
        take(2, "PermissionRequest", input);
        QTRY_COMPARE(sent(), u"turn.start input.required"_s);
        QCOMPARE(state(), u"needs_input"_s);
    }
    // What the program says from now on. Never half of it, as it can be read at any moment.
    void list(const char *status, const char *waitingFor = nullptr)
    {
        QJsonObject one{{"sessionId"_L1, "s1"_L1}, {"status"_L1, QLatin1StringView(status)}};
        if (waitingFor)
            one.insert("waitingFor"_L1, QLatin1StringView(waitingFor));
        const QJsonObject other{{"sessionId"_L1, "s2"_L1}, {"status"_L1, "busy"_L1}};
        answer(QJsonDocument(QJsonArray{other, one}).toJson());
    }
    void answer(const QByteArray &text, const QString &when = u"answer"_s)
    {
        QSaveFile file(m_fixture->at(u"claude/agents-"_s + when));
        // On Windows it cannot be replaced while the program reads it.
        QTRY_VERIFY(file.open(QIODevice::WriteOnly) && file.write(text) == text.size() &&
                    file.commit());
    }
    QList<QJsonObject> calls() const
    {
        QList<QJsonObject> calls;
        const QDir folder(m_fixture->at(u"claude"_s));
        for (const QString &name : folder.entryList({u"*.json"_s}, QDir::Files)) {
            QFile file(folder.filePath(name));
            if (file.open(QIODevice::ReadOnly))
                calls.append(QJsonDocument::fromJson(file.readAll()).object());
        }
        return calls;
    }
    // Until it has asked that many times more, so that it has seen what the list says now.
    void letItLook(int times = 3)
    {
        const qsizetype before = calls().size();
        QTRY_VERIFY(calls().size() >= before + times);
    }
    QString sent() const { return m_fixture->sink.types(); }
    const Event &last() const { return m_fixture->sink.events.last(); }
    QString state() const
    {
        SessionTimeline timeline;
        for (const Event &event : m_fixture->sink.events) {
            const auto read = Event::fromJson(event.toJson());
            if (!read)
                qFatal("the collector refuses it");
            timeline.apply(*read, {});
        }
        return toText(timeline.session().state);
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<AccountIds> m_accounts;
    std::unique_ptr<SessionQueues> m_queues;
    std::unique_ptr<AnsweredApprovals> m_approvals;
};

void AnsweredApprovalsTest::init()
{
    testing::guardPrograms();
    cleanup();
    m_fixture = std::make_unique<QueueFixture>();
    m_fixture->write(u"claude/answer"_s, R"({"loggedIn": false, "authMethod": "none"})");
    QVERIFY(QDir().mkpath(m_fixture->paths.dataFolder(App::Watcher)));
#ifdef Q_OS_WIN
    const QString program = u"/fake_claude.exe"_s;
#else
    const QString program = u"/fake_claude"_s;
#endif
    m_fixture->config.summaries.claude = QCoreApplication::applicationDirPath() + program;
    SessionQueues::Options options;
    options.hold = 1ms;
    options.transcriptWait = 40ms;
    options.askForRemote = [](const QString &) { return std::optional(QString()); };
    // It says which folders may be asked for, and has asked for none itself: the queues do without.
    m_accounts =
        std::make_unique<AccountIds>(m_fixture->paths, m_fixture->config, AccountIds::Options());
    m_queues =
        std::make_unique<SessionQueues>(m_fixture->paths, m_fixture->config, m_fixture->cache,
                                        m_fixture->sink, nullptr, nullptr, options);
}

void AnsweredApprovalsTest::cleanup()
{
    m_approvals.reset();
    m_queues.reset();
    m_accounts.reset();
    m_fixture.reset();
}

void AnsweredApprovalsTest::watch(AnsweredApprovals::Options options)
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"FAKE_CLAUDE_FOLDER"_s, m_fixture->at(u"claude"_s));
    options.environment = environment;
    if (options.most == AnsweredApprovals::Options().most) {
        options.first = 1ms;
        options.least = 10ms;
        options.most = 10ms;
        options.settle = 10ms;
    }
    options.limit = 30s;
    m_approvals = std::make_unique<AnsweredApprovals>(
        m_fixture->paths, m_fixture->config, m_fixture->cache, *m_queues, *m_accounts, options);
}

void AnsweredApprovalsTest::readsTheList()
{
    const auto sessions = claudeAgent().sessionsIn(R"([
        {"pid": 1, "cwd": "/a", "kind": "interactive", "sessionId": "a", "status": "busy"},
        {"pid": 2, "sessionId": "b", "status": "waiting", "waitingFor": "permission prompt"},
        {"pid": 3, "sessionId": "c", "status": "idle"},
        {"pid": 4, "sessionId": "d"}])");
    QVERIFY(sessions);
    QCOMPARE(sessions->size(), 4);
    QVERIFY(sessions->value(u"a"_s) == ListedSession::Works);
    QVERIFY(sessions->value(u"b"_s) == ListedSession::Waits);
    QVERIFY(sessions->value(u"c"_s) == ListedSession::Other);
    QVERIFY(sessions->value(u"d"_s) == ListedSession::Other);
    QVERIFY(claudeAgent().sessionsIn("[]"));
}

void AnsweredApprovalsTest::readsNoOtherAnswer_data()
{
    QTest::addColumn<QByteArray>("output");
    QTest::newRow("nothing") << QByteArray();
    QTest::newRow("a text") << QByteArray("error: unknown option '--json'");
    QTest::newRow("an object") << QByteArray(R"({"sessions": []})");
}

void AnsweredApprovalsTest::readsNoOtherAnswer()
{
    QFETCH(const QByteArray, output);
    QVERIFY(!claudeAgent().sessionsIn(output));
}

void AnsweredApprovalsTest::worksAgainOnceApproved()
{
    list("waiting", "permission prompt");
    watch();
    ask();
    letItLook();
    QCOMPARE(sent(), u"turn.start input.required"_s);
    list("busy");
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
    QVERIFY(last().origin == EventOrigin::Protocol);
    QVERIFY(last().confidence == Confidence::Announced);
    QVERIFY(last().tool.isEmpty());
    // It asks no more, and the session goes on as any other.
    QTRY_VERIFY(m_queues->isIdle());
    const qsizetype asked = calls().size();
    QTest::qWait(100);
    QCOMPARE(calls().size(), asked);
    QVERIFY(m_fixture->cache.find(u"claude:s1"_s)->openTurn);
}

void AnsweredApprovalsTest::aReminderIsTheSameWait_data()
{
    QTest::addColumn<QString>("subagent");
    QTest::newRow("the session's own") << QString();
    QTest::newRow("a subagent's") << u"a1"_s;
}

// Claude Code tells of the dialog again after six seconds.
void AnsweredApprovalsTest::aReminderIsTheSameWait()
{
    QFETCH(const QString, subagent);
    list("waiting", "permission prompt");
    watch();
    ask(subagent.isEmpty() ? QJsonObject() : QJsonObject{{"agent_id"_L1, subagent}});
    letItLook();
    take(8, "Notification", {{"notification_type"_L1, "permission_prompt"_L1}});
    QTRY_COMPARE(sent(), u"turn.start input.required input.required"_s);
    list("busy");
    QTRY_COMPARE(sent(), u"turn.start input.required input.required tool.end"_s);
    QCOMPARE(last().subagentId, subagent);
    QCOMPARE(state(), u"working"_s);
}

// It seems to work for a moment, and then the next dialog comes.
void AnsweredApprovalsTest::betweenTwoApprovals()
{
    list("waiting", "permission prompt");
    watch();
    ask();
    letItLook();
    answer(R"([{"sessionId": "s1", "status": "busy"}])", u"once"_s);
    QTRY_VERIFY(!QFile::exists(m_fixture->at(u"claude/agents-once"_s)));
    letItLook();
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(state(), u"needs_input"_s);
}

// A version that does not tell of approvals calls such a session busy.
void AnsweredApprovalsTest::neverSeenToWait()
{
    list("busy");
    AnsweredApprovals::Options options;
    options.giveUp = 300ms;
    watch(options);
    ask();
    letItLook();
    QCOMPARE(sent(), u"turn.start input.required"_s);
    // After a while it stops asking.
    qsizetype asked = -1;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&] {
            const qsizetype before = std::exchange(asked, calls().size());
            QTest::qWait(150);
            return before == asked;
        }(),
        30000);
    QCOMPARE(state(), u"needs_input"_s);
}

// Then the turn ends, or the model goes on, and its hooks tell.
void AnsweredApprovalsTest::aDeclinedOne()
{
    list("waiting", "permission prompt");
    watch();
    ask();
    letItLook();
    list("idle");
    letItLook();
    QCOMPARE(sent(), u"turn.start input.required"_s);
}

// The tool was over before the answer about it came.
void AnsweredApprovalsTest::theHookComesFirst()
{
    list("waiting", "permission prompt");
    watch();
    ask();
    const QString before = m_fixture->cache.find(u"claude:s1"_s)->lastEventId;
    take(5, "PostToolUse", {{"tool_name"_L1, "Bash"_L1}});
    take(6, "Stop");
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end turn.end"_s);
    m_queues->approvalGiven(u"claude:s1"_s, before, {}, QDateTime::currentDateTimeUtc());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required tool.end turn.end"_s);
    QCOMPARE(state(), u"finished"_s);
}

void AnsweredApprovalsTest::asksOnlyDuringAnApproval_data()
{
    QTest::addColumn<QString>("tool");
    QTest::newRow("a question") << u"AskUserQuestion"_s;
    QTest::newRow("a plan") << u"ExitPlanMode"_s;
}

// The tools that ask end with the answer.
void AnsweredApprovalsTest::asksOnlyDuringAnApproval()
{
    QFETCH(const QString, tool);
    list("busy");
    watch();
    const QJsonObject input{
        {"questions"_L1, QJsonArray{QJsonObject{{"question"_L1, "Which one?"_L1}}}}};
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "PermissionRequest", {{"tool_name"_L1, tool}, {"tool_input"_L1, input}});
    QTRY_COMPARE(sent(), u"turn.start input.required"_s);
    QTest::qWait(100);
    QCOMPARE(calls().size(), 0);
}

void AnsweredApprovalsTest::aListThatCannotBeRead()
{
    answer("error: unknown command");
    watch();
    ask();
    QTRY_COMPARE(calls().size(), 3);
    QTest::qWait(100);
    QCOMPARE(calls().size(), 3);
    QCOMPARE(state(), u"needs_input"_s);
}

// Each folder has a list of its own. One that was not chosen here is not asked for.
void AnsweredApprovalsTest::asksForTheSessionsFolder()
{
    list("waiting", "permission prompt");
    watch();
    ask();
    letItLook(1);
    const QJsonObject call = calls().first();
    QCOMPARE(call["arguments"_L1].toArray().toVariantList().sliced(1),
             (QVariantList{u"agents"_s, u"--json"_s}));
    QVERIFY(!call["environment"_L1].toObject().contains("CLAUDE_CONFIG_DIR"_L1));
    QCOMPARE(QFileInfo(call["folder"_L1].toString()),
             QFileInfo(m_fixture->paths.dataFolder(App::Watcher)));

    init();
    for (const QString &folder : {m_fixture->at(u"elsewhere"_s), QDir::homePath() + u"/.claude"_s})
        QVERIFY(QDir().mkpath(folder));
    list("waiting", "permission prompt");
    watch();
    take(1, "PermissionRequest", {{"tool_name"_L1, "Bash"_L1}}, m_fixture->at(u"elsewhere"_s));
    QTRY_COMPARE(sent(), u"input.required"_s);
    QTest::qWait(100);
    QCOMPARE(calls().size(), 0);
}

void AnsweredApprovalsTest::theSessionSaysIt_data()
{
    QTest::addColumn<bool>("beforeTheHook");
    QTest::newRow("after the hook") << false;
    QTest::newRow("before the hook") << true;
}

// Then the list is not asked for.
void AnsweredApprovalsTest::theSessionSaysIt()
{
    QFETCH(const bool, beforeTheHook);
    AnsweredApprovals::Options options;
    options.first = 1h;
    options.most = 1h;
    options.settle = 10ms;
    watch(options);
    tell(1, "busy");
    if (beforeTheHook)
        tell(2, "waiting");
    ask();
    if (!beforeTheHook)
        tell(3, "waiting");
    QCOMPARE(sent(), u"turn.start input.required"_s);
    tell(9, "busy");
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
    QVERIFY(last().origin == EventOrigin::Protocol);
    QCOMPARE(last().time.time_since_epoch().count(), kMorning.addSecs(9).toMSecsSinceEpoch());
    QCOMPARE(calls().size(), 0);
    QTRY_VERIFY(m_queues->isIdle());
}

// The next dialog comes before it has worked for long enough.
void AnsweredApprovalsTest::betweenTwoThatItSays()
{
    AnsweredApprovals::Options options;
    options.first = 1h;
    options.most = 1h;
    options.settle = 300ms;
    watch(options);
    ask();
    tell(3, "waiting");
    tell(4, "busy");
    tell(4, "waiting");
    QTest::qWait(500);
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(state(), u"needs_input"_s);
}

// What the session says needs no program to be run for its folder.
void AnsweredApprovalsTest::whereNobodyMayAsk()
{
    const QString folder = m_fixture->at(u"elsewhere"_s);
    QVERIFY(QDir().mkpath(folder));
    watch();
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}}, folder);
    take(2, "PermissionRequest", {{"tool_name"_L1, "Bash"_L1}}, folder);
    QTRY_COMPARE(sent(), u"turn.start input.required"_s);
    tell(3, "waiting");
    tell(9, "busy");
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
    QCOMPARE(calls().size(), 0);
}

// The list still tells of it, only later.
void AnsweredApprovalsTest::whatItSaidGotLost()
{
    list("waiting", "permission prompt");
    watch();
    ask();
    tell(3, "waiting");
    list("busy");
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
}

// That it worked before it waited says nothing of the approval.
void AnsweredApprovalsTest::whatItSaidBefore()
{
    list("idle");
    watch();
    ask();
    tell(1, "busy");
    letItLook();
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(state(), u"needs_input"_s);
}

QTEST_GUILESS_MAIN(AnsweredApprovalsTest)
#include "tst_answeredapprovals.moc"
