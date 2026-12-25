// What Codex's hooks say (docs/codex.md, "What happens, and what the hooks say").
#include "HookEvents.h"
#include "watcher/Agent.h"
#include "watcher/AgentEvent.h"
#include "watcher/CodexAdapter.h"
#include "watcher/CodexTools.h"

#include <QDir>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

QJsonObject tool(const char *name, const QJsonObject &input = {})
{
    return {{"tool_name"_L1, QLatin1StringView(name)}, {"tool_input"_L1, input}};
}

QJsonObject asking(const char *field, const char *question)
{
    return {{"questions"_L1,
             QJsonArray{QJsonObject{{QLatin1StringView(field), QLatin1StringView(question)}},
                        QJsonObject{{"question"_L1, "And then?"_L1}}}}};
}

QJsonObject with(QJsonObject input, QLatin1StringView name, const QJsonValue &value)
{
    input.insert(name, value);
    return input;
}

} // namespace

class CodexAdapterTest : public QObject
{
    Q_OBJECT

private slots:
    void types_data();
    void types();
    void whatSaysNothing_data();
    void whatSaysNothing();
    void common();
    void aPrompt();
    void ourSkills_data();
    void ourSkills();
    void theAnswerToAQuestion();
    void approvals();
    void questions();
    void theTurnsEnd();
    void aRequestThatFailed();
    void subagents();
    void tools();
    void folders();
    void worktrees();
};

void CodexAdapterTest::types_data()
{
    QTest::addColumn<QString>("hookName");
    QTest::addColumn<QJsonObject>("input");
    QTest::addColumn<QString>("type");
    const auto row = [](const char *title, const char *hookName, const QJsonObject &input,
                        const char *type) {
        QTest::newRow(title) << QString::fromLatin1(hookName) << input << QString::fromLatin1(type);
    };
    row("a new session", "SessionStart", {{"source"_L1, "startup"_L1}}, "session.start");
    row("a resumed session", "SessionStart", {{"source"_L1, "resume"_L1}}, "session.start");
    row("a prompt", "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}}, "turn.start");
    row("a tool begins", "PreToolUse", tool("Bash"), "tool.start");
    row("a tool ends", "PostToolUse", tool("Bash"), "tool.end");
    row("an approval", "PermissionRequest", tool("Bash"), "input.required");
    row("a question", "PreToolUse", tool("request_user_input_async"), "input.required");
    row("a question in plan mode", "PreToolUse", tool("request_user_input"), "input.required");
    row("its answer", "PostToolUse", tool("request_user_input"), "tool.end");
    row("the turn is done", "Stop", {}, "turn.end");
    row("the turn is canceled", "Interrupt", {}, "turn.end");
    row("a request failed", "PostModelRequest", {{"status"_L1, "failed"_L1}}, "turn.error");
    row("a subagent begins", "SubagentStart", {{"agent_id"_L1, "a1"_L1}}, "subagent.start");
    row("a subagent ends", "SubagentStop", {{"agent_id"_L1, "a1"_L1}}, "subagent.end");
    row("a compaction", "PreCompact", {{"trigger"_L1, "manual"_L1}}, "context.compact");
    row("the session is closed", "SessionEnd", {{"reason"_L1, "other"_L1}}, "session.end");
}

void CodexAdapterTest::types()
{
    QFETCH(QString, hookName);
    QFETCH(QJsonObject, input);
    QFETCH(QString, type);
    const auto read = readAgentEvent(codexHook(1, hookName, input));
    QVERIFY(read);
    QCOMPARE(toText(read->event.type), type);
    QCOMPARE(read->event.agent, u"codex"_s);
    QCOMPARE(read->event.nativeEvent, hookName);
    QCOMPARE(read->event.needs.has_value(), type == "input.required"_L1);
    QCOMPARE(read->event.id, u"00000000000000000000000000000001-event"_s);
}

void CodexAdapterTest::whatSaysNothing_data()
{
    QTest::addColumn<HandOver>("event");
    const auto row = [](const char *title, const char *name, const QJsonObject &input) {
        QTest::newRow(title) << codexHook(1, QString::fromLatin1(name), input);
    };
    const QJsonObject inSubagent{{"agent_id"_L1, "a1"_L1}};
    row("a question is no answer", "PostToolUse", tool("request_user_input_async"));
    row("a request that worked", "PostModelRequest", {{"status"_L1, "completed"_L1}});
    row("the end of a compaction", "PostCompact", {});
    row("what a subagent is told", "UserPromptSubmit", inSubagent);
    row("a subagent's turn ends", "Stop", inSubagent);
    row("a subagent is broken off", "Interrupt", inSubagent);
    row("a subagent's request failed", "PostModelRequest",
        with(inSubagent, "status"_L1, "failed"_L1));
    row("a hook of the future", "Telepathy", {});
    QTest::newRow("no session") << codexHook(1, u"Stop"_s, {}, QString());
}

void CodexAdapterTest::whatSaysNothing()
{
    QFETCH(HandOver, event);
    QVERIFY(!readAgentEvent(event));
}

void CodexAdapterTest::common()
{
    HandOver event = codexHook(1, u"SessionStart"_s,
                               {{"source"_L1, "resume"_L1},
                                {"cwd"_L1, "/work/shop/"_L1},
                                {"model"_L1, "gpt-x"_L1},
                                {"permission_mode"_L1, "default"_L1},
                                {"transcript_path"_L1, "/codex/sessions/r.jsonl"_L1}});
    event.configDir = u"/home/me/.codex-work"_s;
    const auto read = readAgentEvent(event);
    QVERIFY(read);
    QCOMPARE(read->event.sessionId, u"s1"_s);
    QCOMPARE(read->event.cwd, u"/work/shop"_s);
    QCOMPARE(read->event.source, u"resume"_s);
    QCOMPARE(read->event.time, timeFromText(u"2026-12-18T09:00:00Z"));
    QCOMPARE(read->model, u"gpt-x"_s);
    QCOMPARE(read->transcript, u"/codex/sessions/r.jsonl"_s);
    QCOMPARE(read->configFolder, u"/home/me/.codex-work"_s);
    QVERIFY(read->event.origin == EventOrigin::Hook);
    QVERIFY(read->event.confidence == Confidence::Announced);
    QVERIFY(!read->event.open); // nothing is known of where else it could be opened

    QCOMPARE(
        readAgentEvent(codexHook(2, u"SessionEnd"_s, {{"reason"_L1, "other"_L1}}))->event.reason,
        u"other"_s);
}

void CodexAdapterTest::aPrompt()
{
    const auto read = readAgentEvent(
        codexHook(1, u"UserPromptSubmit"_s,
                  {{"prompt"_L1, "Fix the cart\nand its tests"_L1}, {"turn_id"_L1, "t1"_L1}}));
    QVERIFY(read);
    QCOMPARE(read->event.title, u"Fix the cart"_s);
    QVERIFY(read->event.titleSource == TitleSource::Prompt);
    QCOMPARE(read->prompt, u"Fix the cart\nand its tests"_s);
    QCOMPARE(read->event.turnId, u"t1"_s);
    QVERIFY(!read->question);
}

void CodexAdapterTest::ourSkills_data()
{
    QTest::addColumn<QString>("prompt");
    QTest::addColumn<Report>("report");
    QTest::addColumn<bool>("isOurs");
    const auto row = [](const char *title, const QString &prompt, Report report, bool isOurs) {
        QTest::newRow(title) << prompt << report << isOurs;
    };
    row("the summary", u"$highraven-summary"_s, Report::Summary, true);
    row("with space and more", u" $highraven-summary please\n"_s, Report::Summary, true);
    row("the progress", u"$highraven-progress"_s, Report::Progress, true);
    row("an interval", u"$highraven-progress every 10 minutes"_s, Report::Progress, true);
    row("stop", u"$highraven-progress stop"_s, Report::None, true);
    row("a link", u"[$highraven-summary](/a b/(c)/skills/highraven-summary/SKILL.md)"_s,
        Report::Summary, true);
    row("a link and more",
        u"[$highraven-progress](C:\\a\\skills\\highraven-progress\\SKILL.md) stop"_s, Report::None,
        true);
    row("the window", u"$highraven-open"_s, Report::None, true);
    row("codex exec", u"/highraven-summary"_s, Report::Summary, true);
    row("another", u"$highraven-summary2"_s, Report::None, false);
    row("another link", u"[$imagegen](/skills/imagegen/SKILL.md) a cart"_s, Report::None, false);
    row("only the name", u"highraven-summary"_s, Report::None, false);
    row("talked about", u"run $highraven-summary"_s, Report::None, false);
    row("nothing", QString(), Report::None, false); // a skill that came as an input of its own
}

void CodexAdapterTest::ourSkills()
{
    QFETCH(const QString, prompt);
    QFETCH(const Report, report);
    QFETCH(const bool, isOurs);
    const auto read = readAgentEvent(
        codexHook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, prompt}, {"turn_id"_L1, "t1"_L1}}));
    QVERIFY(read);
    QCOMPARE(read->event.type, EventType::TurnStart);
    QCOMPARE(read->report, report);
    QCOMPARE(read->isForReport, isOurs);
    QCOMPARE(read->event.forReport, isOurs);
    QCOMPARE(read->event.title.isEmpty(), isOurs || prompt.isEmpty());
}

// It comes as a prompt, and is neither a new turn nor a title.
void CodexAdapterTest::theAnswerToAQuestion()
{
    const auto read = readAgentEvent(codexHook(
        1, u"UserPromptSubmit"_s,
        {{"prompt"_L1,
          "<send_user_message_question_reply>\nMerge it\n</send_user_message_question_reply>"_L1}}));
    QVERIFY(read);
    QCOMPARE(read->event.type, EventType::ToolEnd);
    QCOMPARE(read->event.tool, u"request_user_input_async"_s);
    QVERIFY(read->event.title.isEmpty());
    QVERIFY(read->prompt.isEmpty());
    QVERIFY(read->question && read->question->isEmpty());
}

void CodexAdapterTest::approvals()
{
    const auto read = readAgentEvent(
        codexHook(1, u"PermissionRequest"_s, tool("Bash", {{"command"_L1, "rm -r build"_L1}})));
    QVERIFY(read);
    QCOMPARE(read->event.needs->reason, u"approval"_s);
    QCOMPARE(read->event.needs->tool, u"Bash"_s);
    QVERIFY(read->event.needs->message.isEmpty()); // the command stays on this machine
    QVERIFY(read->reviewInTranscript);             // perhaps a model answers it
    QVERIFY(!read->question);

    // Which of several calls at once it was about: the hook of the approval has no ID.
    const auto after = [](const char *command) {
        return readAgentEvent(codexHook(3, u"PostToolUse"_s,
                                        tool("Bash", {{"command"_L1, QLatin1StringView(command)}})))
            ->callId;
    };
    QVERIFY(!read->callId.isEmpty());
    QVERIFY(!read->callId.contains("rm"_L1));
    QCOMPARE(after("rm -r build"), read->callId);
    QVERIFY(after("git status") != read->callId);

    const auto inSubagent = readAgentEvent(
        codexHook(2, u"PermissionRequest"_s, with(tool("Bash"), "agent_id"_L1, "a1"_L1)));
    QCOMPARE(inSubagent->event.needs->subagentId, u"a1"_s);
}

void CodexAdapterTest::questions()
{
    auto read = readAgentEvent(codexHook(
        1, u"PreToolUse"_s, tool("request_user_input_async", asking("question", "Merge it now?"))));
    QVERIFY(read);
    QCOMPARE(read->event.needs->reason, u"question"_s);
    QCOMPARE(read->event.needs->message, u"Merge it now?"_s);
    QCOMPARE(read->question, u"Merge it now?"_s); // it stays open
    QVERIFY(read->event.needs->canWait);
    QVERIFY(!read->reviewInTranscript);

    read = readAgentEvent(
        codexHook(2, u"PreToolUse"_s, tool("request_user_input_async", asking("title", "Merge?"))));
    QCOMPARE(read->event.needs->message, u"Merge?"_s);

    // Plan mode waits for this one, so its end is the answer.
    read = readAgentEvent(
        codexHook(3, u"PreToolUse"_s, tool("request_user_input", asking("question", "Which?"))));
    QCOMPARE(read->event.needs->message, u"Which?"_s);
    QVERIFY(!read->question);
    QVERIFY(!read->event.needs->canWait);
}

void CodexAdapterTest::theTurnsEnd()
{
    auto read =
        readAgentEvent(codexHook(1, u"Stop"_s, {{"last_assistant_message"_L1, "It is fixed."_L1}}));
    QCOMPARE(read->event.stopReason, u"end_turn"_s);
    QCOMPARE(read->reply, u"It is fixed."_s);
    read = readAgentEvent(codexHook(2, u"Interrupt"_s, {{"turn_id"_L1, "t1"_L1}}));
    QCOMPARE(read->event.stopReason, u"cancelled"_s);
    QVERIFY(read->reply.isEmpty());
}

void CodexAdapterTest::aRequestThatFailed()
{
    const auto read = readAgentEvent(
        codexHook(1, u"PostModelRequest"_s, {{"status"_L1, "failed"_L1}, {"turn_id"_L1, "t7"_L1}}));
    QVERIFY(read);
    QVERIFY(read->failureInTranscript); // Codex can try again
    QCOMPARE(read->event.turnId, u"t7"_s);
}

void CodexAdapterTest::subagents()
{
    const auto read =
        readAgentEvent(codexHook(1, u"SubagentStop"_s,
                                 {{"agent_id"_L1, "a1"_L1},
                                  {"agent_type"_L1, "explorer"_L1},
                                  {"agent_transcript_path"_L1, "/codex/sessions/a1.jsonl"_L1}}));
    QVERIFY(read);
    QCOMPARE(read->event.subagentId, u"a1"_s);
    QCOMPARE(read->event.subagentType, u"explorer"_s);
    QCOMPARE(read->subagentTranscript, u"/codex/sessions/a1.jsonl"_s);
}

void CodexAdapterTest::tools()
{
    const auto shell = readAgentEvent(
        codexHook(1, u"PostToolUse"_s,
                  with(tool("Bash", {{"command"_L1, "gh pr create"_L1}}), "tool_response"_L1,
                       "https://github.com/example/shop/pull/3\n"_L1)));
    QVERIFY(shell && shell->call);
    QCOMPARE(shell->call->command, u"gh pr create"_s);
    QCOMPARE(shell->call->responseTexts(),
             QStringList{u"https://github.com/example/shop/pull/3\n"_s});
    QVERIFY(shell->call->paths.isEmpty());

    const ToolCall patch = codexCall(u"apply_patch"_s,
                                     {{"command"_L1, "*** Begin Patch\n"
                                                     "*** Update File: src/cart.cpp\n"
                                                     "@@\n-old\n+new\n"
                                                     "*** Move to: src/basket.cpp\n"
                                                     "*** Add File: /work/other/new.txt\n+text\n"
                                                     "*** Delete File: gone.txt\n"
                                                     "*** Update File: src/cart.cpp\n"
                                                     "*** End Patch\n"_L1}},
                                     {});
    QCOMPARE(patch.paths, QStringList({u"src/cart.cpp"_s, u"src/basket.cpp"_s,
                                       u"/work/other/new.txt"_s, u"gone.txt"_s}));
    QVERIFY(patch.command.isEmpty()); // it is a patch, and no command line

    const ToolCall picture = codexCall(u"view_image"_s, {{"path"_L1, "/work/a.png"_L1}}, {});
    QCOMPARE(picture.paths, QStringList{u"/work/a.png"_s});
    QVERIFY(patch.isWork);
    QVERIFY(!picture.isWork);

    const QJsonObject text{{"type"_L1, "text"_L1}, {"text"_L1, "done"_L1}};
    const ToolCall server =
        codexCall(u"mcp__notes__add"_s, {}, QJsonObject{{"content"_L1, QJsonArray{text}}});
    QVERIFY(server.responseTexts().contains(u"done"_s));
}

// Which folders are Codex's. Only whether auth.json is there matters, never what it holds.
void CodexAdapterTest::folders()
{
    const QTemporaryDir folder;
    const QString home = folder.path();
    QVERIFY(QDir().mkpath(home + u"/.codex-work/sessions"_s));
    QVERIFY(QDir().mkpath(home + u"/.codex-empty"_s));
    QVERIFY(QDir().mkpath(home + u"/codex/sessions"_s)); // somebody's own
    const Agent &codex = codexAgent();
    QCOMPARE(codex.foldersIn(home), QStringList({home + u"/.codex"_s, home + u"/.codex-work"_s}));
    QVERIFY(codex.hasUsed(home + u"/.codex-work"_s));
    QVERIFY(!codex.hasUsed(home + u"/.codex-empty"_s));
    QVERIFY(codex.takesSkill() && !codex.takesIntervals());

    qputenv("CODEX_HOME", "/somewhere/else/");
    QCOMPARE(codex.usualFolder(), u"/somewhere/else"_s);
    qunsetenv("CODEX_HOME");
    QCOMPARE(codex.usualFolder(), QDir::homePath() + u"/.codex"_s);
}

void CodexAdapterTest::worktrees()
{
    const Agent &codex = codexAgent();
    QCOMPARE(codex.projectOfWorktree(u"/home/me/.codex/worktrees/1a2b/shop/src"_s), u"shop"_s);
    QCOMPARE(codex.projectOfWorktree(u"/home/me/.codex-work/worktrees/1a2b/shop"_s), u"shop"_s);
    QCOMPARE(codex.projectOfWorktree(u"/home/me/.codex/worktrees/1a2b"_s), QString());
    QCOMPARE(codex.projectOfWorktree(u"/work/shop/worktrees/1a2b/x"_s), QString());
}

QTEST_GUILESS_MAIN(CodexAdapterTest)
#include "tst_codexadapter.moc"
