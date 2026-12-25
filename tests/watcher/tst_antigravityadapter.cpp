// What Antigravity's hooks say (docs/antigravity.md, "Events used").
#include "HookEvents.h"
#include "watcher/Agent.h"
#include "watcher/AgentEvent.h"
#include "watcher/AntigravityAdapter.h"
#include "watcher/AntigravityTools.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

QJsonObject tool(const char *name, const QJsonObject &args = {}, int step = 4)
{
    return {
        {"stepIdx"_L1, step},
        {"toolCall"_L1,
         QJsonObject{{"id"_L1, "c1"_L1}, {"name"_L1, QLatin1StringView(name)}, {"args"_L1, args}}}};
}

QJsonObject with(QJsonObject input, QLatin1StringView name, const QJsonValue &value)
{
    input.insert(name, value);
    return input;
}

QJsonObject ofSubagent(QJsonObject input = {})
{
    input.insert("conversationId"_L1, "a1"_L1);
    return input;
}

const QJsonObject kAsk =
    tool("ask_question",
         {{"questions"_L1, QJsonArray{QJsonObject{{"question"_L1, "Red or blue?"_L1},
                                                  {"options"_L1, QJsonArray{"Red"_L1, "Blue"_L1}}},
                                      QJsonObject{{"question"_L1, "And then?"_L1}}}}});

QJsonObject plan(bool asks, const QString &path = u"C:\\Users\\me\\brain\\plan.md"_s)
{
    return tool("write_file", {{"Path"_L1, path},
                               {"Content"_L1, "# Secret plan"_L1},
                               {"ArtifactMetadata"_L1, QJsonObject{{"RequestFeedback"_L1, asks}}}});
}

} // namespace

class AntigravityAdapterTest : public QObject
{
    Q_OBJECT

private slots:
    void types_data();
    void types();
    void whatSaysNothing_data();
    void whatSaysNothing();
    void common();
    void aPrompt();
    void ourSkills();
    void goingOn();
    void commands();
    void questions();
    void plans();
    void theTurnsEnd_data();
    void theTurnsEnd();
    void aLimitOfItsOwn();
    void workThatGoesOn();
    void anError();
    void subagents();
    void tools();
    void folders();
    void shells();
    void whatItCanReport();
    void archives_data();
    void archives();
    void titles_data();
    void titles();
    void whereArchivesAre();
};

void AntigravityAdapterTest::types_data()
{
    QTest::addColumn<QString>("hookName");
    QTest::addColumn<QJsonObject>("input");
    QTest::addColumn<QString>("type");
    const auto row = [](const char *title, const char *hookName, const QJsonObject &input,
                        const char *type) {
        QTest::newRow(title) << QString::fromLatin1(hookName) << input << QString::fromLatin1(type);
    };
    row("a conversation", "SessionStart", {}, "session.start");
    row("a turn", "PreInvocation", {{"invocationNum"_L1, 0}}, "turn.start");
    row("the model again", "PreInvocation", {{"invocationNum"_L1, 2}}, "tool.end");
    row("a tool begins", "PreToolUse", tool("run_command"), "tool.start");
    row("a tool ends", "PostToolUse", tool("run_command"), "tool.end");
    row("a question", "PreToolUse", kAsk, "input.required");
    row("its answer", "PostToolUse", kAsk, "tool.end");
    row("the turn is done", "Stop", {{"terminationReason"_L1, "NO_TOOL_CALL"_L1}}, "turn.end");
    row("the turn failed", "Stop", {{"terminationReason"_L1, "ERROR"_L1}}, "turn.error");
    row("a subagent begins", "PreInvocation", ofSubagent(), "subagent.start");
    row("a subagent's tool", "PostToolUse", ofSubagent(tool("read_file")), "tool.end");
    row("a subagent ends", "Stop", ofSubagent({{"fullyIdle"_L1, true}}), "subagent.end");
}

void AntigravityAdapterTest::types()
{
    QFETCH(QString, hookName);
    QFETCH(QJsonObject, input);
    QFETCH(QString, type);
    const auto read = readAgentEvent(antigravityHook(1, hookName, input));
    QVERIFY(read);
    QCOMPARE(toText(read->event.type), type);
    QCOMPARE(read->event.agent, u"antigravity"_s);
    QCOMPARE(read->event.nativeEvent, hookName);
    QCOMPARE(read->event.sessionId, u"s1"_s);
    QCOMPARE(read->event.subagentId, input.value("conversationId"_L1).toString());
    QCOMPARE(read->event.needs.has_value(), type == "input.required"_L1);
    QVERIFY(read->event.origin == EventOrigin::Hook);
    QVERIFY(read->event.confidence == Confidence::Announced);
}

void AntigravityAdapterTest::whatSaysNothing_data()
{
    QTest::addColumn<HandOver>("event");
    QTest::newRow("a subagent's conversation")
        << antigravityHook(1, u"SessionStart"_s, ofSubagent());
    QTest::newRow("a subagent that still works")
        << antigravityHook(1, u"Stop"_s, ofSubagent({{"fullyIdle"_L1, false}}));
    QTest::newRow("after the model") << antigravityHook(1, u"PostInvocation"_s);
    QTest::newRow("a hook of the future") << antigravityHook(1, u"Telepathy"_s);
    QTest::newRow("no conversation") << antigravityHook(1, u"Stop"_s, {}, QString());
}

void AntigravityAdapterTest::whatSaysNothing()
{
    QFETCH(HandOver, event);
    QVERIFY(!readAgentEvent(event));
}

void AntigravityAdapterTest::common()
{
    const auto read =
        readAgentEvent(antigravityHook(1, u"SessionStart"_s,
                                       {{"cwd"_L1, "/work/shop/"_L1},
                                        {"modelName"_L1, "gemini-x"_L1},
                                        {"transcriptPath"_L1, "/brain/s1/t.jsonl"_L1}}));
    QVERIFY(read);
    QCOMPARE(read->event.cwd, u"/work/shop"_s);
    QCOMPARE(read->event.source, u"startup"_s);
    QCOMPARE(read->event.time, timeFromText(u"2026-12-18T09:00:00Z"));
    QCOMPARE(read->model, u"gemini-x"_s);
    QCOMPARE(read->transcript, u"/brain/s1/t.jsonl"_s);
    QVERIFY(!read->event.open);

    // Before 1.5.22 nothing said whose a conversation is.
    HandOver old = antigravityHook(1, u"Stop"_s);
    old.input.remove("rootConversationId"_L1);
    QCOMPARE(readAgentEvent(old)->event.sessionId, u"s1"_s);
    QCOMPARE(readAgentEvent(old)->event.subagentId, QString());
}

void AntigravityAdapterTest::aPrompt()
{
    const auto read =
        readAgentEvent(antigravityHook(1, u"PreInvocation"_s,
                                       {{"invocationNum"_L1, 0},
                                        {"initialNumSteps"_L1, 3},
                                        {"lastUserInput"_L1, "Fix the icon\nand test it"_L1}}));
    QVERIFY(read);
    QCOMPARE(read->event.title, u"Fix the icon"_s);
    QVERIFY(read->event.titleSource == TitleSource::Prompt);
    QCOMPARE(read->prompt, u"Fix the icon\nand test it"_s);
    QVERIFY(read->mayGoOnByItself);
    QCOMPARE(read->knownSteps, 3);
    QVERIFY(!read->event.toJson().contains("prompt"_L1));
}

// As typed: the hook gets it unchanged.
void AntigravityAdapterTest::ourSkills()
{
    const auto prompted = [](const char *prompt, int number = 0) {
        return readAgentEvent(antigravityHook(1, u"PreInvocation"_s,
                                              {{"invocationNum"_L1, number},
                                               {"initialNumSteps"_L1, 3},
                                               {"lastUserInput"_L1, QLatin1StringView(prompt)}}));
    };
    auto read = prompted("/highraven-summary");
    QVERIFY(read->report == Report::Summary);
    QVERIFY(read->isForReport && read->event.forReport);
    QCOMPARE(read->event.title, QString());
    QCOMPARE(read->knownSteps, 3);
    QVERIFY(prompted("/highraven-progress every 10 minutes")->report == Report::Progress);
    read = prompted("/highraven-progress stop");
    QVERIFY(read->isForReport && read->report == Report::None);
    read = prompted("/highraven-open");
    QVERIFY(read->isForReport && read->report == Report::None);
    read = prompted("run /highraven-summary");
    QVERIFY(!read->isForReport && !read->event.title.isEmpty());
    QVERIFY(!prompted("/highraven-summary", 1)->isForReport); // the same turn goes on
}

void AntigravityAdapterTest::goingOn()
{
    const auto read = readAgentEvent(antigravityHook(
        1, u"PreInvocation"_s,
        {{"invocationNum"_L1, 1}, {"initialNumSteps"_L1, 5}, {"lastUserInput"_L1, "Fix it"_L1}}));
    QVERIFY(read);
    QCOMPARE(read->knownSteps, 5);
    QCOMPARE(read->prompt, QString());
    QCOMPARE(read->event.title, QString());
    QVERIFY(!read->call);
}

// How long one may run says when silence begins to mean something.
void AntigravityAdapterTest::commands()
{
    const auto worry = [](const QJsonObject &input) {
        return readAgentEvent(antigravityHook(1, u"PreToolUse"_s, input))->event.worryAfter;
    };
    const QJsonObject line{{"CommandLine"_L1, "make"_L1}};
    QVERIFY(worry(tool("run_command", with(line, "WaitMsBeforeAsync"_L1, 10000))) == 15s);
    QVERIFY(worry(tool("run_command", with(line, "WaitMsBeforeAsync"_L1, 0))) == 5s);
    QVERIFY(worry(tool("run_command", with(line, "WaitMsBeforeAsync"_L1, 1e300))) <= 2h);
    QVERIFY(worry(tool("run_command", with(line, "WaitMsBeforeAsync"_L1, -5))) == 0s);
    QVERIFY(worry(tool("run_command", line)) == 0s); // the collector's own rule
    QVERIFY(worry(tool("edit_file", {{"Path"_L1, "/a"_L1}})) == 0s);

    const auto read =
        readAgentEvent(antigravityHook(1, u"PreToolUse"_s, tool("run_command", line)));
    QCOMPARE(read->event.tool, u"run_command"_s);
    QCOMPARE(read->callStep, 4);
    QVERIFY(!read->event.toJson().contains("CommandLine"_L1));
}

void AntigravityAdapterTest::questions()
{
    const auto read = readAgentEvent(antigravityHook(1, u"PreToolUse"_s, kAsk));
    QVERIFY(read);
    QCOMPARE(read->event.needs->reason, u"question"_s);
    QCOMPARE(read->event.needs->message, u"Red or blue?"_s);
    QCOMPARE(read->event.needs->tool, u"ask_question"_s);
    QCOMPARE(read->callStep, 4);

    const auto ofOne = readAgentEvent(antigravityHook(1, u"PreToolUse"_s, ofSubagent(kAsk)));
    QCOMPARE(ofOne->event.needs->subagentId, u"a1"_s);
    QCOMPARE(ofOne->callStep, -1); // of another transcript
    // With what it cannot read it still asks.
    const auto odd = readAgentEvent(
        antigravityHook(1, u"PreToolUse"_s, tool("ask_question", {{"questions"_L1, 5}})));
    QCOMPARE(odd->event.needs->message, QString());
}

void AntigravityAdapterTest::plans()
{
    const auto asks = [](const QJsonObject &input) {
        return readAgentEvent(antigravityHook(1, u"PostToolUse"_s, input))->question;
    };
    QCOMPARE(asks(plan(true)), u"Please review plan.md"_s);
    QCOMPARE(asks(plan(true, u"/brain/s1/walk through.md"_s)), u"Please review walk through.md"_s);
    QCOMPARE(asks(plan(true, {})), u"Please review the plan"_s);
    QVERIFY(!asks(plan(false)));
    QVERIFY(!asks(tool("write_file", {{"Path"_L1, "/a"_L1}})));
    QVERIFY(!asks(ofSubagent(plan(true)))); // its parent reads that
}

void AntigravityAdapterTest::theTurnsEnd_data()
{
    QTest::addColumn<QString>("reason");
    QTest::addColumn<QString>("stopReason");
    QTest::newRow("done") << u"NO_TOOL_CALL"_s << u"end_turn"_s;
    QTest::newRow("cancelled") << u"USER_CANCELED"_s << u"cancelled"_s;
    QTest::newRow("another") << u"TERMINAL_STEP_TYPE"_s << u"end_turn"_s;
    QTest::newRow("not said") << QString() << u"end_turn"_s;
}

void AntigravityAdapterTest::theTurnsEnd()
{
    QFETCH(QString, reason);
    QFETCH(QString, stopReason);
    const auto read = readAgentEvent(
        antigravityHook(1, u"Stop"_s, {{"terminationReason"_L1, reason}, {"fullyIdle"_L1, true}}));
    QVERIFY(read);
    QCOMPARE(read->event.stopReason, stopReason);
    QVERIFY(!read->event.background);
    QCOMPARE(read->replyInTranscript, stopReason != "cancelled"_L1);
}

// The work is not done, so it is no plain end.
void AntigravityAdapterTest::aLimitOfItsOwn()
{
    const auto failureOf = [](const QString &reason) {
        const auto read =
            readAgentEvent(antigravityHook(1, u"Stop"_s, {{"terminationReason"_L1, reason}}));
        return read->event.type == EventType::TurnError && read->event.failure
                   ? read->event.failure->reason
                   : QString();
    };
    QCOMPARE(failureOf(u"MAX_INVOCATIONS"_s), u"max_steps"_s);
    QCOMPARE(failureOf(u"MAX_FORCED_INVOCATIONS"_s), u"max_steps"_s);
    QCOMPARE(failureOf(u"MAX_TOKEN_BUDGET_EXCEEDED"_s), u"max_tokens"_s);
    QCOMPARE(failureOf(u"ERROR"_s), QString());
}

void AntigravityAdapterTest::workThatGoesOn()
{
    const auto left = [](const QJsonObject &input) {
        return readAgentEvent(antigravityHook(1, u"Stop"_s, input))->event.background;
    };
    QVERIFY(left({{"fullyIdle"_L1, false}}));
    QVERIFY(!left({{"fullyIdle"_L1, true}}));
    QVERIFY(!left({}));
}

// Its text can hold anything, so it stays here.
void AntigravityAdapterTest::anError()
{
    const auto read = readAgentEvent(antigravityHook(
        1, u"Stop"_s, {{"terminationReason"_L1, "ERROR"_L1}, {"error"_L1, "a secret"_L1}}));
    QVERIFY(read);
    QVERIFY(!QJsonDocument(read->event.toJson()).toJson().contains("secret"));
}

void AntigravityAdapterTest::subagents()
{
    const auto end = readAgentEvent(
        antigravityHook(1, u"Stop"_s,
                        ofSubagent({{"fullyIdle"_L1, true},
                                    {"modelName"_L1, "small"_L1},
                                    {"transcriptPath"_L1, "/brain/a1/t.jsonl"_L1}})));
    QVERIFY(end);
    QCOMPARE(end->subagentTranscript, u"/brain/a1/t.jsonl"_s);
    QCOMPARE(end->transcript, QString());
    QCOMPARE(end->model, QString()); // which is not the session's
    const auto begin = readAgentEvent(antigravityHook(
        1, u"PreInvocation"_s, ofSubagent({{"lastUserInput"_L1, "Look around"_L1}})));
    QVERIFY(begin);
    QCOMPARE(begin->prompt, QString());
    QCOMPARE(begin->knownSteps, -1);
    QCOMPARE(begin->event.title, QString());
}

void AntigravityAdapterTest::tools()
{
    const auto of = [](const char *name, const QJsonObject &args) {
        return antigravityCall({{"name"_L1, QLatin1StringView(name)}, {"args"_L1, args}}, {});
    };
    QCOMPARE(of("run_command", {{"CommandLine"_L1, "git push"_L1}}).command, u"git push"_s);
    for (const char *name : {"read_file", "write_file", "edit_file"})
        QCOMPARE(of(name, {{"Path"_L1, "/a/b"_L1}}).paths, QStringList{u"/a/b"_s});
    QVERIFY(of("read_file", {}).paths.isEmpty());
    QVERIFY(!of("read_file", {{"Path"_L1, "/a/b"_L1}}).isWork);
    QVERIFY(of("edit_file", {{"Path"_L1, "/a/b"_L1}}).isWork);
    const ToolCall server =
        of("call_mcp_tool", {{"ServerName"_L1, "github"_L1},
                             {"ToolName"_L1, "create_pull_request"_L1},
                             {"Arguments"_L1, QJsonObject{{"repo"_L1, "x"_L1}}}});
    QCOMPARE(server.tool, u"mcp__github__create_pull_request"_s);
    QCOMPARE(server.input.value("repo"_L1).toString(), u"x"_s);
}

void AntigravityAdapterTest::folders()
{
    const QTemporaryDir home;
    const Agent &agent = antigravityAgent();
    const QStringList found = agent.foldersIn(home.path());
    QCOMPARE(found, QStringList{home.path() + u"/.gemini/config"_s});
    QVERIFY(QDir().mkpath(found.first()));
    QVERIFY(!agent.hasUsed(found.first())); // it can be Gemini CLI's
    QVERIFY(QDir().mkpath(home.path() + u"/.gemini/antigravity-cli"_s));
    QVERIFY(agent.hasUsed(found.first()));
    QVERIFY(!agent.hasUsed(home.path() + u"/.gemini"_s));
}

void AntigravityAdapterTest::shells()
{
    const Agent &agent = antigravityAgent();
    qunsetenv("ANTIGRAVITY_ROOT_CONVERSATION_ID");
    qunsetenv("ANTIGRAVITY_CONVERSATION_ID");
    QCOMPARE(agent.sessionOfShell(), QString());
    qputenv("ANTIGRAVITY_CONVERSATION_ID", "a1");
    QCOMPARE(agent.sessionOfShell(), u"a1"_s);
    qputenv("ANTIGRAVITY_ROOT_CONVERSATION_ID", "s1"); // in a subagent
    QCOMPARE(agent.sessionOfShell(), u"s1"_s);
    qunsetenv("ANTIGRAVITY_ROOT_CONVERSATION_ID");
    qunsetenv("ANTIGRAVITY_CONVERSATION_ID");
}

void AntigravityAdapterTest::whatItCanReport()
{
    const auto can = antigravityAgent().capabilities();
    QVERIFY(can);
    QVERIFY(can->approval == Capabilities::Wait::Inferred);
    QVERIFY(can->question == Capabilities::Wait::Announced);
    QVERIFY(can->background && can->subagents);
    QVERIFY(!can->contextWindow);
    QVERIFY(antigravityAgent().takesSkill() && !antigravityAgent().takesIntervals());
}

void AntigravityAdapterTest::archives_data()
{
    QTest::addColumn<QByteArray>("note");
    QTest::addColumn<qint64>("at"); // 0: not archived
    // As the app 2.43.1 wrote it.
    QTest::newRow("archived")
        << QByteArray(
               "title:\"Fix it\"  archived:true  archival_status_timestamp:{seconds:1798214652  "
               "nanos:225503000}  last_user_view_time:{seconds:1798214700  nanos:250000000}")
        << qint64(1798214652225);
    QTest::newRow("other spaces")
        << QByteArray("archived: true\narchival_status_timestamp {\n  seconds: 1798214652\n}\n")
        << qint64(1798214652000);
    QTest::newRow("not archived")
        << QByteArray("title:\"Fix it\"  last_user_view_time:{seconds:1798215249}") << qint64(0);
    QTest::newRow("taken back")
        << QByteArray("archived:false  archival_status_timestamp:{seconds:1798214652}")
        << qint64(0);
    QTest::newRow("only its title says so")
        << QByteArray("title:\"a \\\" archived:true archival_status_timestamp:{seconds:5}\"")
        << qint64(0);
    QTest::newRow("not when") << QByteArray(
                                     "archived:true  last_user_view_time:{seconds:1798214652}")
                              << qint64(0);
    QTest::newRow("empty") << QByteArray() << qint64(0);
}

void AntigravityAdapterTest::archives()
{
    QFETCH(QByteArray, note);
    QFETCH(qint64, at);
    const QDateTime found = antigravityArchivedAt(note);
    QCOMPARE(found.isValid(), at > 0);
    if (at > 0)
        QCOMPARE(found.toMSecsSinceEpoch(), at);
}

void AntigravityAdapterTest::titles_data()
{
    QTest::addColumn<QByteArray>("note");
    QTest::addColumn<QString>("title");
    // As the app 2.43.1 wrote it.
    QTest::newRow("as it is") << QByteArray(
                                     "title:\"Test The Shop\"  last_user_view_time:{seconds:1}")
                              << u"Test The Shop"_s;
    QTest::newRow("behind others")
        << QByteArray("archived: true\nother { title: \"no\" }\ntitle: 'It is \"one\"'\n")
        << u"It is \"one\""_s;
    QTest::newRow("escaped") << QByteArray(R"(title:"Caf\303\251 \"A\\B\" \u00e9\nmore")")
                             << u"Caf\u00e9 \"A\\B\" \u00e9 more"_s;
    QTest::newRow("in a text") << QByteArray(R"(note:"title:\"no\"" archived:true)") << QString();
    QTest::newRow("another field") << QByteArray("subtitle:\"no\"") << QString();
    QTest::newRow("no title") << QByteArray("last_user_view_time:{seconds:1}") << QString();
    QTest::newRow("empty") << QByteArray("title:\"\"") << QString();
}

void AntigravityAdapterTest::titles()
{
    QFETCH(QByteArray, note);
    QFETCH(QString, title);
    QCOMPARE(antigravityTitle(note), title);
}

void AntigravityAdapterTest::whereArchivesAre()
{
    const Agent &agent = antigravityAgent();
    QVERIFY(agent.notesArchives());
    for (const char *program : {"antigravity", "antigravity-cli", "antigravity-ide"}) {
        const QString id = u"of-"_s + QLatin1StringView(program);
        QVERIFY(!agent.archivedAt(id).isValid());
        const QString folder =
            QDir::homePath() + u"/.gemini/"_s + QLatin1StringView(program) + u"/annotations/"_s;
        QVERIFY(QDir().mkpath(folder));
        QFile file(folder + id + u".pbtxt"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("title:\"Fix it\" archived:true "
                   "archival_status_timestamp:{seconds:1798214652}");
        file.close();
        QVERIFY(agent.archivedAt(id).isValid());
        // The ID comes from a hook, and is no path.
        QVERIFY(!agent.archivedAt(u"../annotations/"_s + id).isValid());
        QCOMPARE(agent.titleOf(id), u"Fix it"_s);
        QCOMPARE(agent.titleOf(u"../annotations/"_s + id), QString());
        QVERIFY(file.remove());
    }
}

QTEST_GUILESS_MAIN(AntigravityAdapterTest)
#include "tst_antigravityadapter.moc"
