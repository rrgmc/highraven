#include "HookEvents.h"
#include "reporter/AgentEvent.h"
#include "reporter/AntigravityTranscript.h"
#include "reporter/ClaudeTranscript.h"
#include "reporter/CodexTranscript.h"
#include "reporter/FormatWatch.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTest>

#include <span>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

// "task_list" when it was read well, "task_list!" when not.
QString said(const FormatCheck &check)
{
    QStringList said;
    const auto &results = check.results();
    for (auto result = results.cbegin(); result != results.cend(); ++result)
        said.append(toText(result.key()) + (result->isEmpty() ? QString() : u"!"_s));
    return said.join(u' ');
}

QJsonObject toolCall(const QString &tool, const QJsonObject &arguments)
{
    return {{"toolCall"_L1, QJsonObject{{"name"_L1, tool}, {"args"_L1, arguments}}}};
}

// In columns of their own, since the meta-object compiler stumbles over some raw texts.
struct Case {
    const char *name;
    const char *of; // a tool, or an agent
    const char *json;
    const char *expected;
};

constexpr char kPlan[] = "mcp__ccd_turn__update_plan";
constexpr char kWrap[] = "mcp__ccd_turn__wrap_up";
constexpr char kAsk[] = "AskUserQuestion";
constexpr char kMonitor[] = "mcp__ccd_pr__set_monitor";
constexpr char kAutoMerge[] = "mcp__ccd_pr__set_auto_merge";
constexpr char kBind[] = "mcp__ccd_pr__bind_pr";

const Case kTools[] = {
    {"a list", kPlan, R"({"items":[{"content":"a","status":"pending"}]})", "task_list"},
    {"an empty list", kPlan, R"({"items":[]})", "task_list"},
    {"the next step", kPlan, R"({"advance":true})", "task_list"},
    {"steps by number", kPlan, R"({"done":[1],"start":2})", "task_list"},
    {"other fields", kPlan, R"({"steps":[]})", "task_list!"},
    {"nothing", kPlan, R"({})", "task_list!"},
    {"items of texts", kPlan, R"({"items":["a","b"]})", "task_list!"},
    {"a new name for the text", kPlan, R"({"items":[{"title":"a","status":"pending"}]})",
     "task_list!"},
    {"a new status", kPlan, R"({"items":[{"content":"a","status":"paused"}]})", "task_list!"},
    {"a map of items", kPlan, R"({"items":{"a":"pending"}})", "task_list!"},
    {"steps by name", kPlan, R"({"done":["a"]})", "task_list!"},
    {"a question", kWrap, R"({"ask":"Merge?","recap":"Done."})", "question"},
    {"no question", kWrap, R"({"recap":"Done."})", "question"},
    {"a question with parts", kWrap, R"({"ask":{"text":"Merge?"},"recap":"Done."})", "question!"},
    {"an end with new fields", kWrap, R"({"text":"Done."})", "question!"},
    {"questions", kAsk, R"({"questions":[{"question":"Blue?"}]})", "question"},
    {"other questions", kAsk, R"({"asks":[]})", "question!"},
    {"a pull request", kBind, R"({"url":"https://x.example/1"})", "pull_requests"},
    {"a new name for it", kBind, R"({"link":"https://x.example/1"})", "pull_requests!"},
    {"only comments", kMonitor, R"({"address_comments":true})", "pull_requests"},
    {"a switch with more", kAutoMerge, R"({"enabled":"later"})", "pull_requests!"},
    {"any other tool", "Read", R"({"file_path":"a.txt"})", ""},
};

const Case kLines[] = {
    {"a reply", "claude",
     R"({"type":"assistant","message":{"role":"assistant","usage":{"input_tokens":1,"output_tokens":2}}})",
     "tokens"},
    {"without its use", "claude", R"({"type":"assistant","message":{"role":"assistant"}})",
     "tokens!"},
    {"new counts", "claude",
     R"({"type":"assistant","message":{"role":"assistant","usage":{"in":1,"out":2}}})", "tokens!"},
    {"Remote Control", "claude", R"({"type":"bridge-session","bridgeSessionId":"cse_01AB"})",
     "remote_link"},
    {"turned off", "claude", R"({"type":"bridge-session"})", "remote_link"},
    {"a new kind of ID", "claude", R"({"type":"bridge-session","bridgeSessionId":"b:1"})",
     "remote_link!"},
    {"an ID with parts", "claude", R"({"type":"bridge-session","bridgeSessionId":{"id":"cse_1"}})",
     "remote_link!"},
    {"Codex's counts", "codex",
     R"({"type":"event_msg","payload":{"type":"token_count","info":)"
     R"({"total_token_usage":{"input_tokens":1},"last_token_usage":{}}}})",
     "tokens"},
    {"no counts", "codex", R"({"type":"event_msg","payload":{"type":"token_count","info":null}})",
     "tokens"},
    {"Codex's new counts", "codex",
     R"({"type":"event_msg","payload":{"type":"token_count","info":{"total":5}}})", "tokens!"},
    {"counts elsewhere", "codex",
     R"({"type":"event_msg","payload":{"type":"token_count","total":5}})", "tokens!"},
    {"Antigravity's reply", "antigravity",
     R"({"type":"PLANNER_RESPONSE","step_index":3,"status":"DONE",)"
     R"("input_tokens":1,"output_tokens":2})",
     "tokens steps"},
    {"without its tokens", "antigravity",
     R"({"type":"PLANNER_RESPONSE","step_index":3,"status":"DONE"})", "tokens! steps"},
    {"without its number", "antigravity", R"({"type":"PLANNER_RESPONSE","status":"DONE"})",
     "steps!"},
};

void addRows(std::span<const Case> cases)
{
    QTest::addColumn<QString>("of");
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("expected");
    for (const Case &one : cases) {
        QTest::newRow(one.name) << QString::fromLatin1(one.of) << QByteArray(one.json)
                                << QString::fromLatin1(one.expected);
    }
}

} // namespace

// What an update of an agent can change: it is left out, it is said, and nothing else suffers.
class FormatsTest : public QObject
{
    Q_OBJECT

private slots:
    void claudesTools_data() { addRows(kTools); }
    void claudesTools()
    {
        QFETCH(const QString, of);
        QFETCH(const QByteArray, json);
        QFETCH(const QString, expected);
        const QJsonDocument input = QJsonDocument::fromJson(json);
        QVERIFY(input.isObject());
        const auto read = readAgentEvent(
            hook(1, u"PostToolUse"_s, {{"tool_name"_L1, of}, {"tool_input"_L1, input.object()}}));
        QVERIFY(read); // the event itself always comes through
        QCOMPARE(said(read->check), expected);
    }

    void claudesIds()
    {
        HandOver event = hook(1, u"Stop"_s);
        QCOMPARE(said(readAgentEvent(event)->check), QString()); // none is no change
        event.appSession = u"local_1a-2b"_s;
        event.remoteSession = u"session_01AB"_s;
        QCOMPARE(said(readAgentEvent(event)->check), u"app_link remote_link"_s);
        event.appSession = u"desk:7"_s;
        event.remoteSession = u"remote-1"_s;
        const auto changed = readAgentEvent(event);
        QCOMPARE(said(changed->check), u"app_link! remote_link!"_s);
        QCOMPARE(changed->event.open, OpenLinks());
    }

    void transcripts_data() { addRows(kLines); }
    void transcripts()
    {
        QFETCH(const QString, of);
        QFETCH(const QByteArray, json);
        QFETCH(const QString, expected);
        QVERIFY(QJsonDocument::fromJson(json).isObject());
        const TranscriptFormat &format = of == "claude"_L1  ? claudeTranscript()
                                         : of == "codex"_L1 ? codexTranscript()
                                                            : antigravityTranscript();
        TranscriptRead read;
        read.context = 7;
        format.addLine(json, TranscriptKind::Session, read);
        QCOMPARE(said(read.check), expected);
        if (expected.contains("tokens!"_L1)) { // which is no count of 0
            QCOMPARE(read.use, TokenUse());
            QCOMPARE(read.context, 7);
        }
    }

    void codexsTools()
    {
        const auto check = [](const QString &event, const QString &tool, const QJsonObject &input) {
            const auto read = readAgentEvent(
                codexHook(1, event, {{"tool_name"_L1, tool}, {"tool_input"_L1, input}}));
            return read ? said(read->check) : u"no event"_s;
        };
        const QString after = u"PostToolUse"_s;
        QCOMPARE(check(after, u"Bash"_s, {{"command"_L1, "ls"_L1}}), u"tool_calls"_s);
        QCOMPARE(check(after, u"Bash"_s, {{"argv"_L1, "ls"_L1}}), u"tool_calls!"_s);
        QCOMPARE(check(after, u"apply_patch"_s, {{"command"_L1, "--- a.txt"_L1}}),
                 u"tool_calls!"_s);
        const auto plan = [&](const QString &field, const QString &status) {
            const QJsonArray steps{QJsonObject{{field, "a"_L1}, {"status"_L1, status}}};
            return check(after, u"update_plan"_s, {{"plan"_L1, steps}});
        };
        QCOMPARE(plan(u"step"_s, u"completed"_s), u"task_list"_s);
        QCOMPARE(plan(u"step"_s, u"done"_s), u"task_list!"_s);
        QCOMPARE(plan(u"title"_s, u"completed"_s), u"task_list!"_s);
        QCOMPARE(check(after, u"update_plan"_s, {{"explanation"_L1, "b"_L1}}), u"task_list!"_s);
    }

    void antigravitysHooks()
    {
        const auto check = [](const QString &event, const QJsonObject &input) {
            const auto read = readAgentEvent(antigravityHook(1, event, input));
            return read ? said(read->check) : u"no event"_s;
        };
        const QString after = u"PostToolUse"_s;
        QCOMPARE(check(after, toolCall(u"run_command"_s, {{"CommandLine"_L1, "ls"_L1}})),
                 u"tool_calls"_s);
        QCOMPARE(check(after, toolCall(u"run_command"_s, {{"command"_L1, "ls"_L1}})),
                 u"tool_calls!"_s);
        const auto list = [&](const QString &field, const QString &status) {
            const QJsonArray steps{QJsonObject{{field, "a"_L1}, {"status"_L1, status}}};
            return check(after, toolCall(u"update_steps"_s, {{"steps"_L1, steps}}));
        };
        QCOMPARE(list(u"title"_s, u"done"_s), u"task_list"_s);
        QCOMPARE(list(u"title"_s, u"failed"_s), u"task_list"_s);
        QCOMPARE(list(u"title"_s, u"completed"_s), u"task_list!"_s);
        QCOMPARE(list(u"step"_s, u"done"_s), u"task_list!"_s);
        // No step is then taken for one of this turn that was broken off.
        const auto begun = readAgentEvent(antigravityHook(1, u"PreInvocation"_s));
        QVERIFY(begun);
        QCOMPARE(said(begun->check), u"steps!"_s);
        QVERIFY(begun->knownSteps > 1'000'000'000);
    }

    void theWatchSaysItOnce()
    {
        FormatWatch watch;
        FormatCheck wrong;
        wrong.wrong(Reading::TaskList, u"no items"_s);
        FormatCheck well;
        well.well(Reading::TaskList);
        QTest::failOnWarning(QRegularExpression(u".*"_s));
        watch.note(u"claude"_s, well, kMorning);
        QVERIFY(watch.problems().isEmpty());
        QTest::ignoreMessage(
            QtWarningMsg,
            QRegularExpression(u"cannot read the task list of claude: no items - it may"_s));
        watch.note(u"claude"_s, wrong, kMorning);
        watch.note(u"claude"_s, wrong, kMorning.addSecs(60));
        const QJsonObject problem{{"agent"_L1, "Claude Code"_L1},
                                  {"what"_L1, "the task list"_L1},
                                  {"why"_L1, "no items"_L1},
                                  {"since"_L1, "2026-12-18T09:00:00Z"_L1}};
        QCOMPARE(watch.toJson(), QJsonArray{problem});
        watch.note(u"codex"_s, well, kMorning); // another agent's says nothing of it
        QCOMPARE(watch.problems().size(), 1);
        watch.note(u"claude"_s, well, kMorning);
        QVERIFY(watch.problems().isEmpty());
        watch.note(u"claude"_s, wrong, kMorning); // again, and the log has it already
        QCOMPARE(watch.problems().size(), 1);
    }
};

QTEST_GUILESS_MAIN(FormatsTest)
#include "tst_formats.moc"
