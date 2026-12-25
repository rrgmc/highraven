// Sessions of Antigravity through Watcher's queues, up to what the collector makes of them.
#include "QueueFixture.h"
#include "collector/SessionTimeline.h"
#include "support/Wait.h"
#include "watcher/ArchivedSessions.h"
#include "watcher/BrokenTurns.h"
#include "watcher/SessionQueues.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr auto kNever = 60s;

QJsonObject tool(const char *name, const QJsonObject &args = {}, int step = 2)
{
    return {{"stepIdx"_L1, step},
            {"toolCall"_L1, QJsonObject{{"name"_L1, QLatin1StringView(name)}, {"args"_L1, args}}}};
}

QJsonObject command(const char *line, int step = 2)
{
    return tool("run_command",
                {{"CommandLine"_L1, QLatin1StringView(line)}, {"WaitMsBeforeAsync"_L1, 30000}},
                step);
}

QJsonObject model(int number, int steps, const char *prompt = "Fix it")
{
    return {{"invocationNum"_L1, number},
            {"initialNumSteps"_L1, steps},
            {"lastUserInput"_L1, QLatin1StringView(prompt)}};
}

QJsonObject stop(bool idle = true)
{
    return {{"terminationReason"_L1, "NO_TOOL_CALL"_L1}, {"fullyIdle"_L1, idle}};
}

QJsonObject in(QJsonObject input, const char *subagent)
{
    input.insert("conversationId"_L1, QLatin1StringView(subagent));
    return input;
}

QJsonObject question()
{
    return tool("ask_question",
                {{"questions"_L1, QJsonArray{QJsonObject{{"question"_L1, "Red or blue?"_L1}}}}});
}

QByteArray step(int number, const char *type, const char *status)
{
    return "{\"step_index\":" + QByteArray::number(number) + ",\"type\":\"" + type +
           "\",\"status\":\"" + status + "\"}\n";
}

QByteArray reply(int number, const char *text)
{
    return "{\"step_index\":" + QByteArray::number(number) +
           ",\"type\":\"PLANNER_RESPONSE\",\"status\":\"DONE\",\"model\":\"gemini-x\","
           "\"input_tokens\":40,\"cache_read_tokens\":60,\"output_tokens\":10,\"content\":\"" +
           text + "\"}\n";
}

// What I wrote, as the agent wraps it.
QByteArray typed(int number, const char *prompt)
{
    return "{\"step_index\":" + QByteArray::number(number) +
           ",\"source\":\"USER_EXPLICIT\",\"type\":\"USER_INPUT\",\"status\":\"DONE\","
           "\"content\":\"<USER_REQUEST>\\n" +
           prompt +
           "\\n</USER_REQUEST>\\n<ADDITIONAL_METADATA>\\nThe time is: now.\\n"
           "</ADDITIONAL_METADATA>\"}\n";
}

} // namespace

class AntigravitySessionsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void aWholeTurn();
    void shortToolsHaveNoStart();
    void aToolThatWaits();
    void anApproval();
    void noGuessWhereItIsSaid();
    void aQuestionIsNoApproval();
    void whatSaysNothingOfAnApproval();
    void aDeclinedApprovalThatWasSaid();
    void aToolBesideASubagents();
    void aQuestion();
    void aPlanToReview();
    void aQuestionInTheReply();
    void aPlanWinsOverTheReply();
    void aSlowCommand();
    void aNewPromptBesideWork();
    void aPromptIntoATurn();
    void aPromptThatTheHookDoesNotName();
    void theSameWordsBesideWork();
    void aPromptBeforeItsLine();
    void ourSkillIntoATurn();
    void aPromptAfterARestart();
    void theAppsTitle();
    void aServer();
    void aSubagent();
    void theReplyStaysHere();
    void ourSkills();
    void ourSkillBesideWork();
    void aReplyBrokenOff();
    void aDeclinedApproval();
    void aToolThatFailed();
    void aTurnThatGoesOn();
    void whichStepsCount();
    void afterARestart();
    void aBreakThatCannotBeQueued();
    void anArchivedSession();
    void archivedWhileWatcherWasAway();
    void whatAnArchivedSessionLeft();
    void aPromptAfterTheArchive();
    void anArchiveThatCannotBeQueued();

private:
    void start();
    void watch();
    void followArchives();
    // The app's own note of s1, archived that many seconds after kMorning.
    static QString note()
    {
        return QDir::homePath() + u"/.gemini/antigravity/annotations/s1.pbtxt"_s;
    }
    static void archive(int number)
    {
        annotate("title:\"Fix it\"  archived:true  archival_status_timestamp:{seconds:" +
                 QByteArray::number(kMorning.addSecs(number).toSecsSinceEpoch()) +
                 "  nanos:5000000}");
    }
    static void annotate(const QByteArray &text)
    {
        QFile file(note());
        QDir().mkpath(QFileInfo(file).path());
        if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size())
            qFatal("cannot write the note");
    }
    void take(int number, const char *name, QJsonObject input = {})
    {
        if (!input.contains("conversationId"_L1))
            input.insert("transcriptPath"_L1, m_fixture->at(u"t.jsonl"_s));
        // A second apart, as the collector would see them.
        m_queues->take(antigravityHook(number, QString::fromLatin1(name), input, u"s1"_s,
                                       kMorning.addSecs(number)));
    }
    // What the status line hands over.
    void line(int number, bool waits)
    {
        take(number, "StatusLine", {{"toolConfirmationPending"_L1, waits}});
    }
    void transcript(const QByteArray &text)
    {
        m_fixture->write(u"t.jsonl"_s, text, QIODevice::Append);
    }
    QString sent() const { return m_fixture->sink.types(); }
    const Event &last() const { return m_fixture->sink.events.last(); }
    const CachedSession *cached() const { return m_fixture->cache.find(u"antigravity:s1"_s); }
    // What the collector makes of it, with the events as they go over the wire.
    SessionTimeline timeline() const
    {
        SessionTimeline timeline;
        for (const Event &event : m_fixture->sink.events) {
            const auto read = Event::fromJson(event.toJson());
            if (!read)
                qFatal("the collector refuses it");
            timeline.apply(*read, {});
        }
        return timeline;
    }
    QString state() const { return toText(timeline().session().state); }
    QString asksMe() const
    {
        const Session now = timeline().session();
        return now.state == SessionState::NeedsInput && now.needs ? now.needs->message : QString();
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<SessionQueues> m_queues;
    std::unique_ptr<BrokenTurns> m_brokenTurns;
    std::unique_ptr<ArchivedSessions> m_archivedSessions;
    SessionQueues::Options m_options;
};

void AntigravitySessionsTest::init()
{
    QFile::remove(note());
    m_archivedSessions.reset();
    m_brokenTurns.reset();
    m_queues.reset();
    m_fixture = std::make_unique<QueueFixture>();
    m_options = {};
    m_options.hold = 1ms;
    m_options.startHold = 1ms;
    m_options.transcriptWait = 40ms;
    m_options.askForRemote = [](const QString &) { return std::optional(QString()); };
    start();
}

void AntigravitySessionsTest::start()
{
    m_queues =
        std::make_unique<SessionQueues>(m_fixture->paths, m_fixture->config, m_fixture->cache,
                                        m_fixture->sink, nullptr, &m_fixture->accounts, m_options);
}

void AntigravitySessionsTest::watch()
{
    BrokenTurns::Options options;
    options.least = 20ms;
    options.most = 20ms;
    options.settle = 0ms;
    m_brokenTurns = std::make_unique<BrokenTurns>(m_fixture->cache, *m_queues, options);
    m_brokenTurns->start();
}

void AntigravitySessionsTest::followArchives()
{
    ArchivedSessions::Options options;
    options.pause = 10ms;
    m_archivedSessions = std::make_unique<ArchivedSessions>(m_fixture->cache, *m_queues, options);
    m_archivedSessions->start();
}

void AntigravitySessionsTest::aWholeTurn()
{
    m_options.transcriptWait = kNever;
    start();
    transcript(step(0, "USER_INPUT", "DONE"));
    take(1, "SessionStart", {{"modelName"_L1, "gemini-x"_L1}});
    take(2, "PreInvocation", model(0, 1));
    take(3, "PostToolUse", command("make"));
    take(4, "PreInvocation", model(1, 3));
    QTRY_VERIFY(m_queues->isIdle());
    take(5, "Stop", stop());
    QTest::qWait(60);
    QVERIFY(!m_queues->isIdle()); // its last reply is not there yet
    transcript(reply(3, "It is fixed."));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"session.start turn.start turn.end"_s); // the model's calls are no news
    QCOMPARE(state(), u"finished"_s);
    QVERIFY(last().tokens);
    QCOMPARE(last().tokens->input, 40);
    QCOMPARE(last().tokens->cacheRead, 60);
    QCOMPARE(last().tokens->context, 100);
    QCOMPARE(last().tokens->window, 0);
    QCOMPARE(last().tokens->model, u"gemini-x"_s);
    const Session session = timeline().session();
    QCOMPARE(session.title, u"Fix it"_s);
    QVERIFY(session.capabilities);
    QVERIFY(session.capabilities->approval == Capabilities::Wait::Inferred);
}

void AntigravitySessionsTest::shortToolsHaveNoStart()
{
    m_options.startHold = 300ms;
    start();
    QStringList handled;
    m_queues->setHandled([&handled](const QString &id) { handled.append(id.right(1)); });
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    take(2, "PreToolUse", command("ls"));
    QCOMPARE(handled, QStringList({u"1"_s, u"2"_s})); // it is not worth a file in the spool
    take(3, "PostToolUse", command("ls"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start"_s);
    take(4, "PreToolUse", command("make"));
    QTRY_COMPARE(sent(), u"turn.start tool.start"_s);
    // Without this one the start would look like a wait.
    take(5, "PostToolUse", command("make"));
    QTRY_COMPARE(sent(), u"turn.start tool.start tool.end"_s);
    QTRY_COMPARE(handled.size(), 5);
}

void AntigravitySessionsTest::aToolThatWaits()
{
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", command("make install"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start tool.start"_s);
    QVERIFY(last().worryAfter == 35s);
    SessionTimeline timeline = this->timeline();
    const Time began = last().time;
    timeline.advance(began + 34s, {});
    QCOMPARE(timeline.session().state, SessionState::Working);
    timeline.advance(began + 36s, {});
    QCOMPARE(timeline.session().state, SessionState::NeedsInput);
    QVERIFY(timeline.session().mayNeedInput());
    QCOMPARE(timeline.session().needs->tool, u"run_command"_s);
}

// The status line of the command line says when it opens and when I gave it.
void AntigravitySessionsTest::anApproval()
{
    m_options.startHold = 300ms; // the line comes within that
    start();
    QStringList handled;
    m_queues->setHandled([&handled](const QString &id) { handled.append(id.right(1)); });
    take(1, "PreInvocation", model(0, 1));
    line(2, false);
    take(3, "PreToolUse", command("make install"));
    line(4, true);
    line(5, true); // it says so over and over
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(state(), u"needs_input"_s);
    const Session waiting = timeline().session();
    QCOMPARE(waiting.needs->reason, u"approval"_s);
    QCOMPARE(waiting.needs->tool, u"run_command"_s);
    QVERIFY(!waiting.mayNeedInput()); // no guess
    line(6, false);
    line(7, false);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required tool.end"_s);
    QVERIFY(last().origin == EventOrigin::Protocol);
    QCOMPARE(last().accountPlace, u"~/.gemini/config"_s);
    QCOMPARE(state(), u"working"_s); // while the command runs
    take(8, "PostToolUse", command("make install"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"working"_s);
    handled.sort();
    QCOMPARE(handled.size(), 8);
}

void AntigravitySessionsTest::noGuessWhereItIsSaid()
{
    take(1, "PreInvocation", model(0, 1));
    line(2, false);
    take(3, "PreToolUse", command("make"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start"_s);
    QCOMPARE(cached()->openTurn->callStep, 2);        // for a turn that is broken off
    take(4, "PreToolUse", in(command("make"), "a1")); // it says nothing of a subagent's
    QTRY_COMPARE(sent(), u"turn.start tool.start"_s);
    // The app goes on with the session, and it has no status line.
    transcript(reply(3, "Done."));
    take(5, "Stop", stop());
    line(6, false);
    take(20, "PreInvocation", model(0, 5, "Go on"));
    take(21, "PreToolUse", command("make"));
    QTRY_COMPARE(sent(), u"turn.start tool.start turn.end turn.start tool.start"_s);
}

void AntigravitySessionsTest::aQuestionIsNoApproval()
{
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", question());
    line(3, true);
    line(4, false);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(asksMe(), u"Red or blue?"_s);
}

void AntigravitySessionsTest::whatSaysNothingOfAnApproval()
{
    m_options.startHold = kNever; // however slow the computer is, each start is overtaken
    start();
    line(1, true); // of a session that is not known
    QVERIFY(m_queues->isIdle());
    QVERIFY(!cached());
    take(2, "PreInvocation", model(0, 1));
    take(4, "PreToolUse", command("ls"));
    take(5, "PostToolUse", command("ls"));
    line(3, true); // from before the tool ended
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start"_s);
    take(6, "PreToolUse", command("make"));
    line(7, true);
    line(6, false); // overtaken
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"needs_input"_s);
    transcript(reply(3, "Done."));
    take(8, "Stop", stop());
    line(9, false);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"finished"_s);
}

// The turn ends without a word, so its last step still counts once the line has said so.
void AntigravitySessionsTest::aDeclinedApprovalThatWasSaid()
{
    watch();
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", command("make install", 2));
    line(3, true);
    line(4, false);
    QTRY_COMPARE(state(), u"working"_s);
    transcript(step(1, "PLANNER_RESPONSE", "DONE") + step(2, "GENERIC", "ERROR"));
    QTRY_COMPARE(state(), u"finished"_s);
    line(5, true);
    line(6, false);
    QTRY_VERIFY(m_queues->isIdle());
}

void AntigravitySessionsTest::aToolBesideASubagents()
{
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreInvocation", in(model(0, 1), "a1"));
    take(3, "PreToolUse", in(command("make"), "a1"));
    QTRY_VERIFY(m_queues->isIdle());
    take(4, "PostToolUse", command("ls"));
    QTRY_VERIFY(m_queues->isIdle());
    // The session's own tool says nothing of the subagent's, so it is as little news as ever.
    QCOMPARE(sent(), u"turn.start subagent.start tool.start"_s);
    QCOMPARE(last().subagentId, u"a1"_s);
    take(5, "PostToolUse", in(command("make"), "a1"));
    QTRY_COMPARE(sent(), u"turn.start subagent.start tool.start tool.end"_s);
}

void AntigravitySessionsTest::aQuestion()
{
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", question());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(asksMe(), u"Red or blue?"_s);
    take(3, "PostToolUse", question());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
}

void AntigravitySessionsTest::aPlanToReview()
{
    const QJsonObject plan =
        tool("write_file", {{"Path"_L1, "/brain/s1/plan.md"_L1},
                            {"ArtifactMetadata"_L1, QJsonObject{{"RequestFeedback"_L1, true}}}});
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", plan);
    take(3, "PostToolUse", plan);
    take(4, "PreInvocation", model(1, 3));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"working"_s);
    transcript(reply(3, "I wrote a plan."));
    take(5, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(asksMe(), u"Please review plan.md"_s);
    take(6, "PreInvocation", model(0, 5, "Go ahead"));
    transcript(reply(5, "Done."));
    take(7, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"finished"_s);
}

void AntigravitySessionsTest::aQuestionInTheReply()
{
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(2, "Fixed it. **Shall I push it?**"));
    take(2, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(asksMe(), u"Shall I push it?"_s);
    QVERIFY(timeline().session().mayNeedInput()); // it is only read from the text
    QVERIFY(last().origin == EventOrigin::Text);
    QCOMPARE(last().stopReason, u"end_turn"_s);
    QVERIFY(last().tokens);
    take(3, "PreInvocation", model(0, 3, "Yes"));
    transcript(reply(4, "Pushed."));
    take(4, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"finished"_s);
    QVERIFY(last().confidence == Confidence::Announced);
    // While work goes on, the question can wait, until the agent goes on by itself.
    take(5, "PreInvocation", model(0, 5, "Run it"));
    transcript(reply(6, "It runs. Anything else?"));
    take(6, "Stop", stop(false));
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(timeline().session().asksMeanwhile());
    QCOMPARE(timeline().session().needs->message, u"Anything else?"_s);
    take(7, "PreInvocation", model(0, 7, "Run it"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"working"_s);
    QVERIFY(!timeline().session().needs);
}

// What the agent says itself is no guess.
void AntigravitySessionsTest::aPlanWinsOverTheReply()
{
    const QJsonObject plan =
        tool("write_file", {{"Path"_L1, "/brain/s1/plan.md"_L1},
                            {"ArtifactMetadata"_L1, QJsonObject{{"RequestFeedback"_L1, true}}}});
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", plan);
    take(3, "PostToolUse", plan);
    transcript(reply(3, "Is the plan fine?"));
    take(4, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(asksMe(), u"Please review plan.md"_s);
    QVERIFY(!timeline().session().mayNeedInput());
}

// The command goes on after WaitMsBeforeAsync, the turn ends, and the agent wakes up by itself once
// it is over.
void AntigravitySessionsTest::aSlowCommand()
{
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", command("make"));
    QTRY_VERIFY(m_queues->isIdle());
    take(3, "PreInvocation", model(1, 3));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start tool.start tool.end"_s); // it goes on, so it did not wait for me
    transcript(reply(3, "It runs."));
    take(4, "Stop", stop(false));
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(last().background);
    QCOMPARE(state(), u"background"_s);

    take(5, "PostToolUse", command("make"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"background"_s);
    take(6, "PreInvocation", model(0, 4)); // with the same prompt, which is not a new one
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"working"_s);
    transcript(reply(5, "It is built."));
    take(7, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start tool.start tool.end turn.end tool.end turn.end"_s);
    QCOMPARE(state(), u"finished"_s);
    QVERIFY(timeline().session().lastPromptAt == m_fixture->sink.events.first().time);
    QCOMPARE(cached()->prompts, QStringList{u"Fix it"_s});
}

void AntigravitySessionsTest::aNewPromptBesideWork()
{
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(2, "It runs."));
    take(2, "Stop", stop(false));
    take(3, "PreInvocation", model(0, 4, "And now this"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start"_s);
    // After a whole turn the same words are a new prompt.
    transcript(reply(5, "Done."));
    take(4, "Stop", stop());
    take(5, "PreInvocation", model(0, 6, "And now this"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start turn.end turn.start"_s);
}

// The hook says nothing of it, and work that ends later wakes the agent with the same words.
void AntigravitySessionsTest::aPromptIntoATurn()
{
    transcript(typed(0, "Fix it"));
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(typed(3, "Skip the queue"));
    take(2, "PreInvocation", model(1, 4));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.start"_s);
    QCOMPARE(cached()->prompts, QStringList({u"Fix it"_s, u"Skip the queue"_s}));
    const Time asked = last().time;
    transcript(reply(4, "Two of them look."));
    take(3, "Stop", stop(false));
    take(500, "PreInvocation", model(0, 6, "Skip the queue"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.start turn.end tool.end"_s);
    QCOMPARE(state(), u"working"_s);
    QVERIFY(timeline().session().myPromptAt == asked);
    QCOMPARE(timeline().session().title, u"Fix it"_s);
    QCOMPARE(cached()->prompts.size(), 2);
}

// Beside work that goes on, the hook can still have the prompt before.
void AntigravitySessionsTest::aPromptThatTheHookDoesNotName()
{
    transcript(typed(0, "Fix it"));
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(2, "CI runs."));
    take(2, "Stop", stop(false));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(typed(3, "CI failed"));
    take(3, "PreInvocation", model(0, 4));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start"_s);
    QCOMPARE(cached()->prompts.last(), u"CI failed"_s);
    take(4, "PreInvocation", model(1, 6, "CI failed"));
    transcript(reply(6, "I look at it."));
    take(5, "Stop", stop(false));
    take(300, "PreInvocation", model(0, 7, "CI failed"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start turn.end tool.end"_s);
}

void AntigravitySessionsTest::theSameWordsBesideWork()
{
    transcript(typed(0, "Go on"));
    take(1, "PreInvocation", model(0, 1, "Go on"));
    transcript(reply(2, "It runs."));
    take(2, "Stop", stop(false));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(typed(3, "Go on"));
    take(3, "PreInvocation", model(0, 4, "Go on"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start"_s);
    QCOMPARE(cached()->prompts.size(), 2);
}

// Its line can come after the hook that names it. It is still one prompt.
void AntigravitySessionsTest::aPromptBeforeItsLine()
{
    transcript(typed(0, "Fix it"));
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(2, "Done."));
    take(2, "Stop", stop());
    take(3, "PreInvocation", model(0, 3, "And now this"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start"_s);
    transcript(typed(3, "And now this"));
    take(4, "PreInvocation", model(1, 5, "And now this"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start"_s);
    transcript(typed(6, "And now this")); // once more
    take(5, "PreInvocation", model(2, 7, "And now this"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start turn.start"_s);
}

// Its reply is that of the work, so it is no report, and no prompt later on either.
void AntigravitySessionsTest::ourSkillIntoATurn()
{
    transcript(typed(0, "Fix it"));
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(typed(2, "/highraven-summary"));
    take(2, "PreInvocation", model(1, 3));
    transcript(reply(3, "It builds."));
    take(3, "Stop", stop(false));
    take(4, "PreInvocation", model(0, 5, "/highraven-summary"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end tool.end"_s);
    QCOMPARE(cached()->prompts, QStringList(u"Fix it"_s));
    QCOMPARE(cached()->reply, u"It builds."_s);
}

void AntigravitySessionsTest::aPromptAfterARestart()
{
    transcript(typed(0, "Fix it"));
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    const CachedSession kept = CachedSession::fromJson(cached()->toJson());
    QCOMPARE(kept.promptsReadTo, cached()->promptsReadTo);
    QVERIFY(kept.promptsReadTo > 0);
    m_fixture->cache.at(u"antigravity:s1"_s) = kept;
    transcript(typed(3, "Skip the queue"));
    take(2, "PreInvocation", model(1, 4));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.start"_s);
    // One that ran before its transcript was ever read for this: what is there can be old.
    m_fixture->cache.at(u"antigravity:s1"_s).promptsReadTo = -1;
    take(3, "PreInvocation", model(2, 6));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.start"_s);
}

// It is there some time after the first prompt, and I can change it.
void AntigravitySessionsTest::theAppsTitle()
{
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(timeline().session().title, u"Fix it"_s);
    annotate("title:\"Repair The Shop\"");
    transcript(reply(2, "Done."));
    take(2, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end"_s);
    QCOMPARE(timeline().session().title, u"Repair The Shop"_s);
    QVERIFY(!cached()->titleChanged);
    QCOMPARE(CachedSession::fromJson(cached()->toJson()).title, u"Repair The Shop"_s);
    take(3, "PreInvocation", model(0, 4, "And now this"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(timeline().session().title, u"Repair The Shop"_s);
    annotate("title:\"The Shop\"");
    transcript(reply(5, "Done."));
    take(4, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(timeline().session().title, u"The Shop"_s);
}

// The turn's end says nothing of it, and its own end comes whenever that is.
void AntigravitySessionsTest::aServer()
{
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(3, "Started."));
    take(2, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    take(60, "PostToolUse", command("serve"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end"_s);
    QCOMPARE(state(), u"finished"_s);
    take(61, "PreInvocation", model(0, 5)); // when the agent hears of it
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end tool.end"_s);
    QCOMPARE(state(), u"working"_s);
    QCOMPARE(cached()->prompts.size(), 1);
}

// The parent wakes up before the subagent's own end.
void AntigravitySessionsTest::aSubagent()
{
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", tool("invoke_subagent"));
    take(3, "PostToolUse", tool("invoke_subagent"));
    take(4, "SessionStart", in({}, "a1"));
    take(5, "PreInvocation", in(model(0, 1, "Look around"), "a1"));
    transcript(reply(3, "One looks."));
    take(6, "Stop", stop(false));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"background"_s);
    QCOMPARE(timeline().session().subagents, 1);
    take(7, "PostToolUse", in(tool("read_file"), "a1"));
    take(8, "PreInvocation", model(0, 5));
    m_fixture->write(u"a1.jsonl"_s, reply(1, "Nothing here."));
    QJsonObject end = in(stop(), "a1");
    end.insert("transcriptPath"_L1, m_fixture->at(u"a1.jsonl"_s));
    take(9, "Stop", end);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(last().type, EventType::SubagentEnd);
    QCOMPARE(state(), u"working"_s);
    transcript(reply(6, "It found nothing."));
    take(10, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"finished"_s);
    QCOMPARE(timeline().session().subagents, 0);
    QCOMPARE(last().tokens->output, 30); // with the subagent's
    QCOMPARE(timeline().session().title, u"Fix it"_s);
}

void AntigravitySessionsTest::theReplyStaysHere()
{
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(1, "A private reply."));
    take(2, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(cached()->reply, u"A private reply."_s);
    for (const Event &event : std::as_const(m_fixture->sink.events))
        QVERIFY(!QJsonDocument(event.toJson()).toJson().contains("private"));
}

// The report is in the transcript, as every reply is.
void AntigravitySessionsTest::ourSkills()
{
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(1, "Done."));
    take(2, "Stop", stop());
    take(3, "PreInvocation", model(0, 3, "/highraven-summary"));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(reply(3, "The cart works.\\nTests next."));
    take(4, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start turn.end summary"_s);
    QCOMPARE(last().summary, u"The cart works. Tests next."_s);
    QVERIFY(last().summarySource == SummarySource::Manual);
    QCOMPARE(state(), u"finished"_s);
    QCOMPARE(cached()->prompts, QStringList(u"Fix it"_s));
    QCOMPARE(cached()->reply, u"Done."_s);
    take(5, "PreInvocation", model(0, 5, "/highraven-progress"));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(reply(5, "Steps: 3/4\\nNow: Tests"));
    take(6, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(sent().endsWith(u"turn.end progress"_s));
    QCOMPARE(last().progress->percent.value_or(-1), 75);
}

// The agent wakes with the old prompt when its work in the background is over. That reply is none.
void AntigravitySessionsTest::ourSkillBesideWork()
{
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(1, "The build runs."));
    take(2, "Stop", stop(false));
    take(3, "PreInvocation", model(0, 3, "/highraven-summary"));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(reply(3, "The build runs, tests next."));
    take(4, "Stop", stop(false));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start turn.end summary"_s);
    QCOMPARE(state(), u"background"_s);
    take(5, "PreInvocation", model(0, 5, "/highraven-summary"));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(reply(5, "The build is done."));
    take(6, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start turn.end summary tool.end turn.end"_s);
    QCOMPARE(state(), u"finished"_s);
    QCOMPARE(cached()->reply, u"The build is done."_s); // of the session's own work again
}

void AntigravitySessionsTest::aReplyBrokenOff()
{
    watch();
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    QTest::qWait(60);
    QCOMPARE(sent(), u"turn.start"_s);
    transcript(step(0, "USER_INPUT", "DONE") + step(1, "PLANNER_RESPONSE", "CANCELED"));
    QTRY_COMPARE(sent(), u"turn.start turn.end"_s);
    QCOMPARE(last().stopReason, u"cancelled"_s);
    QVERIFY(last().origin == EventOrigin::Text);
    QCOMPARE(last().accountPlace, u"~/.gemini/config"_s);
    QCOMPARE(state(), u"finished"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(!cached()->openTurn); // once only
}

void AntigravitySessionsTest::aDeclinedApproval()
{
    watch();
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", command("make install", 2));
    transcript(step(1, "PLANNER_RESPONSE", "DONE") + step(2, "GENERIC", "RUNNING"));
    QTRY_COMPARE(sent(), u"turn.start tool.start"_s);
    QTest::qWait(60);
    QCOMPARE(sent(), u"turn.start tool.start"_s);
    transcript(step(2, "GENERIC", "ERROR"));
    QTRY_COMPARE(sent(), u"turn.start tool.start turn.end"_s);
    QCOMPARE(state(), u"finished"_s);
}

// The model hears of it and goes on.
void AntigravitySessionsTest::aToolThatFailed()
{
    take(1, "PreInvocation", model(0, 1));
    take(2, "PreToolUse", command("false", 2));
    take(3, "PostToolUse", command("false", 2));
    QTRY_VERIFY(m_queues->isIdle());
    transcript(step(2, "GENERIC", "ERROR"));
    watch();
    QTest::qWait(100);
    QVERIFY(!sent().contains("turn.end"_L1));
    QVERIFY(cached()->openTurn);
}

// A step from before the turn went on says nothing of it.
void AntigravitySessionsTest::aTurnThatGoesOn()
{
    transcript(step(1, "PLANNER_RESPONSE", "CANCELED"));
    take(1, "PreInvocation", model(0, 2));
    QTRY_VERIFY(m_queues->isIdle());
    watch();
    QTest::qWait(100);
    QCOMPARE(sent(), u"turn.start"_s);
}

void AntigravitySessionsTest::whichStepsCount()
{
    using End = TranscriptStep::End;
    const auto isBrokenOff = [](const CachedSession &session, qint64 number, End end) {
        return BrokenTurns::isBrokenOff(session, TranscriptStep{number, end});
    };
    CachedSession session;
    QVERIFY(!isBrokenOff(session, 5, End::BrokenOff)); // no turn is open
    session.openTurn = CachedSession::OpenTurn{u"t"_s, 5, -1};
    QVERIFY(!isBrokenOff(session, 4, End::BrokenOff)); // of the turn before
    QVERIFY(isBrokenOff(session, 5, End::BrokenOff));
    QVERIFY(!isBrokenOff(session, 5, End::Failed));
    QVERIFY(!isBrokenOff(session, 5, End::Other));
    session.openTurn->callStep = 6;
    QVERIFY(!isBrokenOff(session, 5, End::BrokenOff));
    QVERIFY(isBrokenOff(session, 6, End::BrokenOff));
    QVERIFY(isBrokenOff(session, 6, End::Failed));
    QVERIFY(!isBrokenOff(session, 7, End::Failed));
}

void AntigravitySessionsTest::afterARestart()
{
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    SessionCache again(m_fixture->paths);
    QVERIFY(again.load(QDateTime::currentDateTimeUtc(), nullptr));
    const CachedSession *kept = again.find(u"antigravity:s1"_s);
    QVERIFY(kept && kept->openTurn);
    QVERIFY(kept->openTurn == cached()->openTurn);
    QCOMPARE(kept->lastPrompt, cached()->lastPrompt);
    transcript(step(1, "PLANNER_RESPONSE", "CANCELED"));
    watch(); // which finds the turn open
    QTRY_COMPARE(sent(), u"turn.start turn.end"_s);
}

void AntigravitySessionsTest::aBreakThatCannotBeQueued()
{
    watch();
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    m_fixture->sink.isFull = true;
    transcript(step(1, "PLANNER_RESPONSE", "CANCELED"));
    QTRY_VERIFY(m_fixture->sink.refused >= 2); // it tries again
    m_fixture->sink.isFull = false;
    QTRY_COMPARE(sent(), u"turn.start turn.end"_s);
}

// The app says nothing of it, and its process goes on with the other conversations.
void AntigravitySessionsTest::anArchivedSession()
{
    followArchives();
    take(1, "PreInvocation", model(0, 1));
    transcript(reply(2, "Done."));
    take(2, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(staysFalse([this] { return sent().contains("session.end"_L1); }, 100ms));
    archive(60);
    QTRY_COMPARE(sent(), u"turn.start turn.end session.end"_s);
    QCOMPARE(last().reason, u"archived"_s);
    QVERIFY(last().origin == EventOrigin::Protocol);
    QVERIFY(last().confidence == Confidence::Announced);
    QCOMPARE(timeToText(last().time), u"2026-12-18T09:01:00.005Z"_s);
    QCOMPARE(last().accountPlace, u"~/.gemini/config"_s);
    QCOMPARE(state(), u"ended"_s);
    QCOMPARE(timeline().session().title, u"Fix it"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(!cached());
}

void AntigravitySessionsTest::archivedWhileWatcherWasAway()
{
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    archive(60);
    followArchives();
    QTRY_COMPARE(sent(), u"turn.start session.end"_s);
}

// Else the end of a command would set it working again.
void AntigravitySessionsTest::whatAnArchivedSessionLeft()
{
    followArchives();
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    archive(60);
    QTRY_COMPARE(sent(), u"turn.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    take(61, "PostToolUse", command("serve"));
    take(62, "PreInvocation", model(1, 4));
    take(63, "Stop", stop());
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start session.end"_s);
    QVERIFY(!cached());
}

void AntigravitySessionsTest::aPromptAfterTheArchive()
{
    followArchives();
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    archive(60);
    QTRY_COMPARE(sent(), u"turn.start session.end"_s);
    take(120, "PreInvocation", model(0, 4, "One more thing"));
    QTRY_COMPARE(sent(), u"turn.start session.end turn.start"_s);
    QCOMPARE(state(), u"working"_s);
    // The note is still there, and older than the prompt.
    QVERIFY(staysFalse([this] { return sent().endsWith("session.end"_L1); }, 100ms));
    take(121, "PostToolUse", command("make"));
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(cached());
    archive(180);
    QTRY_VERIFY(sent().endsWith("session.end"_L1));
    QVERIFY(last().id != m_fixture->sink.events.at(1).id);
}

void AntigravitySessionsTest::anArchiveThatCannotBeQueued()
{
    followArchives();
    take(1, "PreInvocation", model(0, 1));
    QTRY_VERIFY(m_queues->isIdle());
    m_fixture->sink.isFull = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"could not be queued"_s));
    archive(60);
    QTRY_VERIFY(m_fixture->sink.refused >= 2); // it tries again
    QVERIFY(cached());
    m_fixture->sink.isFull = false;
    QTRY_COMPARE(sent(), u"turn.start session.end"_s);
}

QTEST_GUILESS_MAIN(AntigravitySessionsTest)
#include "tst_antigravitysessions.moc"
