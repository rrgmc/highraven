#include "HookEvents.h"
#include "watcher/Agent.h"
#include "watcher/AgentEvent.h"
#include "watcher/ClaudeMod.h"
#include "watcher/SessionCommand.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

class ClaudeAdapterTest : public QObject
{
    Q_OBJECT

private slots:
    void types_data();
    void types();
    void whatSaysNothing_data();
    void whatSaysNothing();
    void common();
    void theAppsAccount_data();
    void theAppsAccount();
    void links();
    void titles();
    void questions();
    void theOfferToArchive_data();
    void theOfferToArchive();
    void theTurnsEnd();
    void aStoppedTurn();
    void aFailedCall_data();
    void aFailedCall();
    void whatRunsAfterTheTurn();
    void theAgentsOwnPrompt_data();
    void theAgentsOwnPrompt();
    void subagents();
    void ourSkill_data();
    void ourSkill();
    void commands();
    void theModsState();
    void theModsDetails();
    void theModsProgress();
    void theModsSummary();
    void theEffort();
};

void ClaudeAdapterTest::types_data()
{
    QTest::addColumn<QString>("hookName");
    QTest::addColumn<QJsonObject>("input");
    QTest::addColumn<QString>("type");
    QTest::addColumn<QString>("native");
    const auto notice = [](const char *type) {
        return QJsonObject{{"notification_type"_L1, QLatin1StringView(type)}};
    };
    const auto row = [](const char *hookName, const QJsonObject &input, const char *type,
                        const char *native = nullptr) {
        const QString name = QLatin1StringView(hookName);
        QTest::addRow("%s", native ? native : hookName)
            << name << input << QString::fromLatin1(type)
            << (native ? QString::fromLatin1(native) : name);
    };
    row("SessionStart", {}, "session.start");
    row("UserPromptSubmit", {}, "turn.start");
    row("PermissionRequest", {}, "input.required");
    row("PostToolUse", {}, "tool.end");
    row("PostToolUseFailure", {}, "tool.end");
    row("Stop", {}, "turn.end");
    row("StopFailure", {}, "turn.error");
    row("Interrupt", {}, "turn.end");
    row("SubagentStart", {}, "subagent.start");
    row("SubagentStop", {}, "subagent.end");
    row("PreCompact", {}, "context.compact");
    row("SessionEnd", {}, "session.end");
    row("Notification", notice("idle_prompt"), "turn.idle", "Notification:idle_prompt");
    for (const char *type :
         {"permission_prompt", "elicitation_dialog", "elicitation_url_dialog", "agent_needs_input"})
        row("Notification", notice(type), "input.required",
            (QByteArray("Notification:") + type).constData());
}

void ClaudeAdapterTest::types()
{
    QFETCH(QString, hookName);
    QFETCH(QJsonObject, input);
    QFETCH(QString, type);
    QFETCH(QString, native);
    const auto read = readAgentEvent(hook(1, hookName, input));
    QVERIFY(read);
    QCOMPARE(toText(read->event.type), type);
    QCOMPARE(read->event.nativeEvent, native);
    QCOMPARE(read->event.needs.has_value(), type == "input.required"_L1);
    // The same event again, such as from the spool, has the same ID.
    QCOMPARE(read->event.id, u"00000000000000000000000000000001-event"_s);
    QCOMPARE(readAgentEvent(hook(1, hookName, input))->event.id, read->event.id);
}

void ClaudeAdapterTest::whatSaysNothing_data()
{
    QTest::addColumn<HandOver>("event");
    QTest::newRow("another notification")
        << hook(1, u"Notification"_s, {{"notification_type"_L1, "auth_success"_L1}});
    QTest::newRow("a hook of the future") << hook(1, u"Telepathy"_s);
    QTest::newRow("a call that ends with its turn") << hook(
        1, u"PostToolUseFailure"_s, {{"tool_name"_L1, "Bash"_L1}, {"is_interrupt"_L1, true}});
    QTest::newRow("a subagent that is stopped")
        << hook(1, u"Interrupt"_s, {{"agent_id"_L1, "a1"_L1}});
    QTest::newRow("no session") << hook(1, u"Stop"_s, {}, QString());
    HandOver stranger = hook(1, u"Stop"_s);
    stranger.agent = u"somebody"_s;
    QTest::newRow("an agent that nobody knows") << stranger;
}

void ClaudeAdapterTest::whatSaysNothing()
{
    QFETCH(HandOver, event);
    QVERIFY(!readAgentEvent(event));
}

void ClaudeAdapterTest::common()
{
    HandOver event = hook(7, u"SessionStart"_s,
                          {{"source"_L1, "resume"_L1},
                           {"cwd"_L1, "/work/shop/"_L1},
                           {"transcript_path"_L1, "/config/projects/a.jsonl"_L1}});
    event.at = kMorning.addMSecs(123);
    event.configDir = u"/config"_s;
    const auto read = readAgentEvent(event);
    QCOMPARE(read->event.sessionKey(), u"claude:s1"_s);
    QCOMPARE(read->event.cwd, u"/work/shop"_s);
    QCOMPARE(read->event.source, u"resume"_s);
    QCOMPARE(timeToText(read->event.time), u"2026-12-18T09:00:00.123Z"_s);
    QCOMPARE(read->configFolder, u"/config"_s);
    QCOMPARE(read->transcript, u"/config/projects/a.jsonl"_s);
    QVERIFY(read->event.agentData.isEmpty());
    QVERIFY(read->event.origin == EventOrigin::Hook);
    QVERIFY(read->event.confidence == Confidence::Announced);

    event.remoteControl = true;
    QCOMPARE(readAgentEvent(event)->event.agentData, (QJsonObject{{"remote_control"_L1, true}}));
    QCOMPARE(readAgentEvent(hook(1, u"SessionEnd"_s, {{"reason"_L1, "clear"_L1}}))->event.reason,
             u"clear"_s);
}

void ClaudeAdapterTest::theAppsAccount_data()
{
    QTest::addColumn<QStringList>("above"); // of the hook, the nearest first
    QTest::addColumn<bool>("isApps");
    QTest::addColumn<bool>("isUnsure");
    const QString shell = u"C:\\x\\bash.exe"_s;
    const QString session = u"C:\\x\\claude-code\\2.1.352\\claude.exe"_s;
    const QString app = u"C:\\x\\WindowsApps\\Claude_1\\app\\claude.exe"_s;
    const QString macSession = u"/x/claude-code/2.1/claude.app/Contents/MacOS/claude"_s;
    const QString macApp = u"/Applications/Claude.app/Contents/MacOS/Claude"_s;
    QTest::newRow("the app's") << QStringList{session, app, app} << true << false;
    QTest::newRow("the installer's app")
        << QStringList{session, u"C:\\x\\AnthropicClaude\\app-1.0\\claude.exe"_s} << true << false;
    QTest::newRow("through the Store's alias")
        << QStringList{session, u"C:\\x\\Microsoft\\WindowsApps\\claude.exe"_s} << false << false;
    QTest::newRow("its hook in a shell") << QStringList{shell, session, app} << true << false;
    QTest::newRow("started by one") << QStringList{session, session, app} << false << false;
    QTest::newRow("started in a shell of one")
        << QStringList{session, shell, session, app} << false << false;
    QTest::newRow("the app's, on a Mac")
        << QStringList{macSession, u"/Applications/Claude.app/Contents/Helpers/disclaimer"_s,
                       macApp}
        << true << false;
    QTest::newRow("started by one, on a Mac")
        << QStringList{u"/x/.local/bin/claude"_s, macSession, macApp} << false << false;
    QTest::newRow("nothing is known") << QStringList() << false << true;
}

// What an app's session starts has its variables too, and signs in by its own config folder.
void ClaudeAdapterTest::theAppsAccount()
{
    QFETCH(QStringList, above);
    QFETCH(bool, isApps);
    QFETCH(bool, isUnsure);
    HandOver event = hook(1, u"Stop"_s);
    for (const QString &program : above)
        event.processes.append({100 + event.processes.size(), u"1"_s, program});
    QVERIFY(!readAgentEvent(event)->appAccount); // a terminal's has no such variables
    QVERIFY(!readAgentEvent(event)->isAccountUnsure);
    event.appEmail = u"someone@example.com"_s;
    event.appOrganization = u"1a-2b"_s;
    const auto read = readAgentEvent(event);
    QCOMPARE(read->appAccount.has_value(), isApps);
    QCOMPARE(read->isAccountUnsure, isUnsure);
    if (isApps) {
        QCOMPARE(read->appAccount->email, event.appEmail);
        QCOMPARE(read->appAccount->organization, event.appOrganization);
    }
    QVERIFY(!QJsonDocument(read->event.toJson()).toJson().contains("someone"));
}

void ClaudeAdapterTest::links()
{
    const OpenLinks remote{
        u"https://claude.ai/code/session_01AB"_s, u"claude://claude.ai/code/session_01AB"_s, {}};
    const QString local = u"claude://claude.ai/epitaxy/local_1a-2b"_s;

    // In a terminal, without Remote Control and with it.
    HandOver event = hook(1, u"Stop"_s);
    QCOMPARE(readAgentEvent(event)->event.open, OpenLinks());
    QVERIFY(!readAgentEvent(event)->remoteInTranscript);
    event.remoteSession = u"session_01AB"_s;
    QCOMPARE(readAgentEvent(event)->event.open, remote);
    QVERIFY(!readAgentEvent(event)->remoteInTranscript);

    // In the desktop app, whose hooks do not say whether Remote Control is on.
    event.remoteSession.clear();
    event.appSession = u"local_1a-2b"_s;
    auto read = readAgentEvent(event);
    QCOMPARE(read->event.open, (OpenLinks{{}, {}, local}));
    QVERIFY(read->remoteInTranscript);
    addRemoteLinks(read->event, u"cse_01AB"_s); // as the transcript writes it
    QCOMPARE(read->event.open, (OpenLinks{remote.web, remote.app, local}));
    addRemoteLinks(read->event, {});
    QCOMPARE(read->event.open, (OpenLinks{{}, {}, local}));

    // What ended is still in the app, and nothing connects to it.
    HandOver end = hook(1, u"SessionEnd"_s);
    end.appSession = event.appSession;
    end.remoteSession = u"session_01AB"_s;
    QCOMPARE(readAgentEvent(end)->event.open, (OpenLinks{{}, {}, local}));
    QVERIFY(!readAgentEvent(end)->remoteInTranscript);

    // Not the IDs that are known.
    event.appSession = u"local_1a/../x"_s;
    event.remoteSession = u"session_01AB?q=x"_s;
    QCOMPARE(readAgentEvent(event)->event.open, OpenLinks());
}

void ClaudeAdapterTest::titles()
{
    const auto prompted = readAgentEvent(
        hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix the login\nand the rest"_L1}}));
    QCOMPARE(prompted->event.title, u"Fix the login"_s);
    QCOMPARE(prompted->event.titleSource, TitleSource::Prompt);
    QCOMPARE(prompted->prompt, u"Fix the login\nand the rest"_s);

    const auto named = readAgentEvent(hook(
        1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}, {"session_title"_L1, "Login"_L1}}));
    QCOMPARE(named->event.title, u"Login"_s);
    QCOMPARE(named->event.titleSource, TitleSource::Custom);
    // One that I chose is no place for a key either, but keeps its paths.
    const auto secret = readAgentEvent(
        hook(1, u"Stop"_s, {{"session_title"_L1, "/home/me/shop TOKEN=abcd1234"_L1}}));
    QCOMPARE(secret->event.title, u"/home/me/shop TOKEN=[secret]"_s);

    QCOMPARE(readAgentEvent(hook(1, u"Stop"_s))->event.titleSource, TitleSource::None);

    // Looked for in its file where the hook does not have it.
    QVERIFY(prompted->titleInNotes);
    QVERIFY(!named->titleInNotes);
    QVERIFY(readAgentEvent(hook(1, u"PostToolUse"_s, {{"tool_name"_L1, "Read"_L1}}))->titleInNotes);
    QVERIFY(!readAgentEvent(
                 hook(1, u"PostToolUse"_s, {{"tool_name"_L1, "Read"_L1}, {"agent_id"_L1, "a1"_L1}}))
                 ->titleInNotes);
    QVERIFY(!readAgentEvent(hook(1, u"SessionEnd"_s))->titleInNotes);
}

void ClaudeAdapterTest::questions()
{
    const QJsonObject ask{
        {"tool_name"_L1, "AskUserQuestion"_L1},
        {"tool_input"_L1,
         QJsonObject{{"questions"_L1, QJsonArray{QJsonObject{{"question"_L1, "Blue?"_L1}}}}}}};
    const auto asked = readAgentEvent(hook(1, u"PermissionRequest"_s, ask));
    QCOMPARE(asked->event.needs->reason, u"question"_s);
    QCOMPARE(asked->event.needs->message, u"Blue?"_s);
    QVERIFY(asked->event.needs->options.isEmpty());

    // Of several, the first with the names of its answers, and not what they mean.
    const auto option = [](const char *label) {
        return QJsonObject{{"label"_L1, label}, {"description"_L1, "secret"_L1}};
    };
    const QJsonObject first{{"question"_L1, "Blue?"_L1},
                            {"options"_L1, QJsonArray{option("Yes"), option("See C:\\me\\a.txt")}}};
    const auto several = readAgentEvent(
        hook(1, u"PermissionRequest"_s,
             {{"tool_name"_L1, "AskUserQuestion"_L1},
              {"tool_input"_L1,
               QJsonObject{{"questions"_L1,
                            QJsonArray{first, QJsonObject{{"question"_L1, "Then?"_L1}}}}}}}));
    QCOMPARE(several->event.needs->message, u"Blue?"_s);
    QCOMPARE(several->event.needs->options, (QStringList{u"Yes"_s, u"See a.txt"_s}));
    QCOMPARE(several->event.needs->questions, 2);
    QVERIFY(!QJsonDocument(several->event.toJson()).toJson().contains("secret"));

    // A plan is one to approve, and stays on this machine.
    const auto plan =
        readAgentEvent(hook(1, u"PermissionRequest"_s,
                            {{"tool_name"_L1, "ExitPlanMode"_L1},
                             {"tool_input"_L1, QJsonObject{{"plan"_L1, "secret"_L1}}}}));
    QVERIFY(plan->event.needs->isPlan());
    QCOMPARE(plan->event.needs->message, QString());
    QVERIFY(!QJsonDocument(plan->event.toJson()).toJson().contains("secret"));

    // The buttons at the end of a turn. The app's own have only the name of what they do.
    const auto buttons = readAgentEvent(
        hook(1, u"PostToolUse"_s,
             {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1},
              {"tool_input"_L1,
               QJsonObject{{"ask"_L1, "Merge it?"_L1},
                           {"actions"_L1, QJsonArray{QJsonObject{{"action"_L1, "create_pr"_L1}},
                                                     QJsonObject{{"label"_L1, "Not now"_L1}}}}}}}));
    QCOMPARE(buttons->options, (QStringList{u"Create pr"_s, u"Not now"_s}));

    // Its end means that it is answered, so the turn does not end by asking it.
    QVERIFY(!readAgentEvent(hook(1, u"PostToolUse"_s, ask))->question);

    const auto shell =
        readAgentEvent(hook(1, u"PermissionRequest"_s,
                            {{"tool_name"_L1, "Bash"_L1},
                             {"agent_id"_L1, "a1"_L1},
                             {"tool_input"_L1, QJsonObject{{"command"_L1, "rm secret"_L1}}}}));
    QCOMPARE(shell->event.needs->reason, u"approval"_s);
    QCOMPARE(shell->event.needs->tool, u"Bash"_s);
    QCOMPARE(shell->event.needs->message, u"Run rm?"_s);
    QCOMPARE(shell->event.needs->subagentId, u"a1"_s);
    QVERIFY(!QJsonDocument(shell->event.toJson()).toJson().contains("secret"));

    const auto page = readAgentEvent(hook(
        1, u"PermissionRequest"_s,
        {{"tool_name"_L1, "WebFetch"_L1},
         {"tool_input"_L1, QJsonObject{{"url"_L1, "https://me:secret@example.com/secret?a=1"_L1},
                                       {"prompt"_L1, "secret"_L1}}}}));
    QCOMPARE(page->event.needs->message, u"Open example.com?"_s);
    QVERIFY(!QJsonDocument(page->event.toJson()).toJson().contains("secret"));

    // One whose question cannot be read says nothing of a tool.
    const auto unknown =
        readAgentEvent(hook(1, u"PermissionRequest"_s, {{"tool_name"_L1, "AskUserQuestion"_L1}}));
    QCOMPARE(unknown->event.needs->message, QString());

    const auto wrapped = [](const QString &question) {
        return readAgentEvent(hook(1, u"PostToolUse"_s,
                                   {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1},
                                    {"tool_input"_L1, QJsonObject{{"ask"_L1, question}}}}))
            ->question;
    };
    const auto canWait = [](const QJsonObject &input) {
        return readAgentEvent(
                   hook(1, u"PostToolUse"_s,
                        {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1}, {"tool_input"_L1, input}}))
            ->questionCanWait;
    };
    QVERIFY(canWait({{"ask"_L1, "Merge it?"_L1}}));
    QVERIFY(!canWait({{"ask"_L1, "Merge it?"_L1}, {"blocked"_L1, true}}));
    QCOMPARE(wrapped(u"Merge it?"_s), std::optional(u"Merge it?"_s));
    QCOMPARE(wrapped({}), std::optional(QString()));
    QVERIFY(!readAgentEvent(hook(1, u"PostToolUse"_s, {{"tool_name"_L1, "Read"_L1}}))->question);
}

void ClaudeAdapterTest::theOfferToArchive_data()
{
    QTest::addColumn<QJsonValue>("actions");
    QTest::addColumn<bool>("isOffer");
    const QJsonObject archive{{"action"_L1, "archive"_L1}};
    const QJsonObject reply{{"label"_L1, "Fix it"_L1}};
    QTest::newRow("as the app has it") << QJsonValue(QJsonArray{archive}) << true;
    QTest::newRow("with a label")
        << QJsonValue(QJsonArray{
               QJsonObject{{"action"_L1, "archive"_L1}, {"label"_L1, "Archive"_L1}}})
        << true;
    QTest::newRow("another choice too") << QJsonValue(QJsonArray{archive, reply}) << false;
    // What a later version may send is a question like any other.
    QTest::newRow("another action")
        << QJsonValue(QJsonArray{QJsonObject{{"action"_L1, "archive_session"_L1}}}) << false;
    QTest::newRow("only a label")
        << QJsonValue(QJsonArray{QJsonObject{{"label"_L1, "archive"_L1}}}) << false;
    QTest::newRow("no actions") << QJsonValue(QJsonValue::Undefined) << false;
    QTest::newRow("null") << QJsonValue() << false;
    QTest::newRow("an empty list") << QJsonValue(QJsonArray{}) << false;
    QTest::newRow("a text") << QJsonValue(u"[{\"action\":\"archive\"}]"_s) << false;
    QTest::newRow("an object") << QJsonValue(archive) << false;
    QTest::newRow("a list of texts") << QJsonValue(QJsonArray{"archive"_L1}) << false;
    // Not QJsonArray{QJsonArray{...}}, which MSVC takes for a copy of the inner one.
    QJsonArray nested;
    nested.append(QJsonArray{archive});
    QTest::newRow("a list in a list") << QJsonValue(nested) << false;
    QTest::newRow("an action that is a number")
        << QJsonValue(QJsonArray{QJsonObject{{"action"_L1, 1}}}) << false;
    QTest::newRow("an action that is an object")
        << QJsonValue(QJsonArray{QJsonObject{{"action"_L1, archive}}}) << false;
}

void ClaudeAdapterTest::theOfferToArchive()
{
    QFETCH(const QJsonValue, actions);
    QFETCH(const bool, isOffer);
    const auto wrapped = [](const QJsonObject &input) {
        return readAgentEvent(
            hook(1, u"PostToolUse"_s,
                 {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1}, {"tool_input"_L1, input}}));
    };
    QJsonObject input{{"ask"_L1, "Archive this session?"_L1}, {"recap"_L1, "Merged."_L1}};
    if (!actions.isUndefined())
        input.insert("actions"_L1, actions);
    const auto read = wrapped(input);
    QVERIFY(read);
    QCOMPARE(read->offersArchive, isOffer);
    // It is there in either case, for one that is no offer.
    QCOMPARE(read->question, std::optional(u"Archive this session?"_s));

    // One that it stops for is a question.
    input.insert("blocked"_L1, true);
    QVERIFY(!wrapped(input)->offersArchive);
    // Without a text that can be read, the app has nothing to show either.
    input.remove("blocked"_L1);
    for (const QJsonValue &ask : {QJsonValue(), QJsonValue(5), QJsonValue(QJsonObject())}) {
        input.insert("ask"_L1, ask);
        const auto odd = wrapped(input);
        QVERIFY(odd);
        QVERIFY(!odd->offersArchive);
    }
}

void ClaudeAdapterTest::theTurnsEnd()
{
    const auto read = readAgentEvent(
        hook(1, u"Stop"_s,
             {{"last_assistant_message"_L1, "All done."_L1},
              {"model"_L1, "some-model"_L1},
              {"context_window"_L1, QJsonObject{{"context_window_size"_L1, 1000000}}}}));
    QCOMPARE(read->event.stopReason, u"end_turn"_s);
    QCOMPARE(read->reply, u"All done."_s);
    QCOMPARE(read->model, u"some-model"_s);
    QCOMPARE(read->window, 1000000);

    // A command that watches CI is a wait on it, and no other work.
    const QJsonArray watching{QJsonObject{{"type"_L1, "shell"_L1},
                                          {"status"_L1, "running"_L1},
                                          {"command"_L1, "gh run watch 5 --exit-status"_L1}},
                              QJsonObject{{"type"_L1, "shell"_L1},
                                          {"status"_L1, "completed"_L1},
                                          {"command"_L1, "gh pr checks 3 --watch"_L1}}};
    auto watches = readAgentEvent(hook(1, u"Stop"_s, {{"background_tasks"_L1, watching}}));
    QVERIFY(!watches->leavesWork);
    QCOMPARE(watches->ciWatches, (QList<CiWait>{{CiWait::Kind::Watch, kRunOnly}}));
    QJsonArray both = watching;
    both.append(QJsonObject{
        {"type"_L1, "shell"_L1}, {"status"_L1, "running"_L1}, {"command"_L1, "npm run dev"_L1}});
    watches = readAgentEvent(hook(1, u"Stop"_s, {{"background_tasks"_L1, both}}));
    QVERIFY(watches->leavesWork);
    QCOMPARE(watches->ciWatches.size(), 1);
}

// M20: what still runs at a turn's end, as Claude Code's documents give `background_tasks`.
void ClaudeAdapterTest::aStoppedTurn()
{
    // As 2.1.358 sends it.
    const auto read = readAgentEvent(
        hook(1, u"Interrupt"_s,
             {{"source"_L1, "user"_L1}, {"reason"_L1, "stop"_L1}, {"via"_L1, "client"_L1}}));
    QCOMPARE(read->event.stopReason, kStopCanceled);
    QVERIFY(!read->event.runningSubagents); // it says nothing of them
    QVERIFY(!read->leavesWork);
    QVERIFY(read->reply.isEmpty());
}

void ClaudeAdapterTest::aFailedCall_data()
{
    QTest::addColumn<QString>("tool");
    QTest::addColumn<QJsonObject>("input");
    QTest::newRow("a command") << u"Bash"_s << QJsonObject{{"command"_L1, "git push --tags"_L1}};
    QTest::newRow("an edit") << u"Edit"_s << QJsonObject{{"file_path"_L1, "/work/shop/a.cpp"_L1}};
    QTest::newRow("our skill") << u"Skill"_s << QJsonObject{{"skill"_L1, "highraven-summary"_L1}};
    QTest::newRow("a question") << u"mcp__ccd_turn__wrap_up"_s
                                << QJsonObject{{"ask"_L1, "Merge it?"_L1}};
    // Such input is why a call fails, and no sign that the format has changed.
    QTest::newRow("a list that cannot be read")
        << u"mcp__ccd_turn__update_plan"_s << QJsonObject{{"items"_L1, "none"_L1}};
}

// It shows that the session works, and nothing that it would have done counts.
void ClaudeAdapterTest::aFailedCall()
{
    QFETCH(QString, tool);
    QFETCH(QJsonObject, input);
    const auto read = readAgentEvent(hook(1, u"PostToolUseFailure"_s,
                                          {{"tool_name"_L1, tool},
                                           {"tool_input"_L1, input},
                                           {"error"_L1, "Exit code 1\nsecret"_L1},
                                           {"is_interrupt"_L1, false}}));
    QVERIFY(read);
    QCOMPARE(read->event.tool, tool);
    QVERIFY(read->check.results().isEmpty());
    QVERIFY(!read->question);
    QVERIFY(read->report == Report::None);
    QVERIFY(read->call->command.isEmpty());
    QVERIFY(read->call->paths.isEmpty());
    QVERIFY(!read->call->isWork);
    QVERIFY(!read->call->tasks);
    QVERIFY(!QJsonDocument(read->event.toJson()).toJson().contains("secret"));
}

void ClaudeAdapterTest::whatRunsAfterTheTurn()
{
    const auto stop = [](const QJsonArray &tasks) {
        return readAgentEvent(hook(1, u"Stop"_s, {{"background_tasks"_L1, tasks}}));
    };
    const auto task = [](const char *id, const char *type, const char *status) {
        return QJsonObject{{"id"_L1, QLatin1StringView(id)},
                           {"type"_L1, QLatin1StringView(type)},
                           {"status"_L1, QLatin1StringView(status)},
                           {"description"_L1, "what it does"_L1}};
    };
    // A command running, and one that is over.
    auto read = stop({task("b1", "shell", "running")});
    QVERIFY(read->leavesWork);
    QCOMPARE(read->event.runningSubagents, 0);
    QVERIFY(!stop({task("b1", "shell", "completed")})->leavesWork);
    // A monitor.
    read = stop({task("m1", "monitor", "running")});
    QVERIFY(read->leavesWork);
    QCOMPARE(read->event.runningSubagents, 0);
    // The watch on an artifact that the session published, as 2.1.358 lists it, is no work.
    QJsonObject artifactWatch = task("s1", "monitor", "running");
    artifactWatch["description"_L1] =
        "live updates for artifact https://claude.ai/artifact/abc (auto-armed on publish)"_L1;
    QVERIFY(!stop({artifactWatch})->leavesWork);
    // It hides nothing that runs beside it.
    QVERIFY(stop({artifactWatch, task("b1", "shell", "running")})->leavesWork);
    QVERIFY(stop({task("m1", "monitor", "running"), artifactWatch})->leavesWork);
    // Two subagents, which have events of their own, and one that is over.
    read = stop({task("a1", "subagent", "running"), task("a2", "subagent", "running"),
                 task("a3", "subagent", "completed")});
    QVERIFY(!read->leavesWork);
    QCOMPARE(read->event.runningSubagents, 2);
    // A list that is empty: nothing runs.
    read = stop({});
    QVERIFY(!read->leavesWork);
    QCOMPARE(read->event.runningSubagents, 0);
    // None at all: nothing is said, and the collector goes by what it knows.
    read = readAgentEvent(hook(1, u"Stop"_s));
    QVERIFY(!read->leavesWork);
    QVERIFY(!read->event.runningSubagents);
    // Only a turn's end says it.
    QVERIFY(!readAgentEvent(
                 hook(1, u"SubagentStop"_s,
                      {{"agent_id"_L1, "a1"_L1},
                       {"background_tasks"_L1, QJsonArray{task("a2", "subagent", "running")}}}))
                 ->event.runningSubagents);
}

void ClaudeAdapterTest::theAgentsOwnPrompt_data()
{
    QTest::addColumn<QString>("prompt");
    QTest::addColumn<bool>("isOwn");
    const auto add = [](const char *name, const QString &prompt, bool isOwn) {
        QTest::newRow(name) << prompt << isOwn;
    };
    const QString peer = u"Another Claude session sent a message:\n"_s;
    add("work in the background ended",
        u"<task-notification>\n<task-id>b1</task-id>\n<status>completed</status>"_s, true);
    add("CI told by the app", u"<ci-monitor-event>\nA check failed."_s, true);
    add("another agent", peer + u"<agent-message from=\"a1\">\nDone.\n</agent-message>"_s, true);
    add("another session",
        peer + u"<cross-session-message from=\"s2\">\nDone.\n</cross-session-message>"_s, true);
    add("a tag in the middle", u"Look at <task-notification> here"_s, false);
    add("CI in the middle", u"What is <ci-monitor-event>?"_s, false);
    add("a peer's tag at the start", u"<agent-message from=\"a1\"> is what I see"_s, false);
    add("a peer's tag in the middle", u"What does <cross-session-message from=\"s2\"> say?"_s,
        false);
    add("a peer's first line alone", peer, false);
    add("a peer's first line with my words", peer + u"what is <agent-message from=\"a1\">?"_s,
        false);
    add("a tag cut short", peer + u"<agent-message"_s, false);
    add("a longer tag", peer + u"<agent-messages from=\"a1\">"_s, false);
    add("a peer's message in the middle",
        u"I got this. "_s + peer + u"<agent-message from=\"a1\">\nDone.\n</agent-message>"_s,
        false);
    // These begin prompts of mine too.
    add("a reminder", u"<system-reminder>\nA note.\n</system-reminder>\nAdd a cart"_s, false);
    add("a command", u"<command-name>/deploy</command-name>"_s, false);
    add("a command's message", u"<command-message>deploy</command-message>"_s, false);
    add("a shell command", u"<bash-input>ls</bash-input>"_s, false);
    add("pasted text", u"<pasted_content>a</pasted_content>"_s, false);
    add("nothing", QString(), false);
}

// M20 and M25: the agent goes on by itself with a prompt of its own, or another session wrote it.
void ClaudeAdapterTest::theAgentsOwnPrompt()
{
    QFETCH(QString, prompt);
    QFETCH(bool, isOwn);
    const auto read = readAgentEvent(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, prompt}}));
    QCOMPARE(read->event.type, EventType::TurnStart);
    QCOMPARE(read->isOwnPrompt, isOwn);
    QCOMPARE(read->event.toJson().value("own"_L1).toBool(), isOwn);
    if (isOwn) {
        QCOMPARE(read->event.titleSource, TitleSource::None);
        QCOMPARE(read->event.title, QString());
        QCOMPARE(read->prompt, QString());
    } else {
        QCOMPARE(read->event.titleSource, TitleSource::Prompt);
        QCOMPARE(read->prompt, prompt);
    }
}

void ClaudeAdapterTest::subagents()
{
    const auto read =
        readAgentEvent(hook(1, u"SubagentStop"_s,
                            {{"agent_id"_L1, "a1"_L1},
                             {"agent_type"_L1, "Explore"_L1},
                             {"agent_transcript_path"_L1, "/config/agent-a1.jsonl"_L1}}));
    QCOMPARE(read->event.subagentId, u"a1"_s);
    QCOMPARE(read->event.subagentType, u"Explore"_s);
    QCOMPARE(read->subagentTranscript, u"/config/agent-a1.jsonl"_s);
}

void ClaudeAdapterTest::ourSkill_data()
{
    QTest::addColumn<QString>("prompt");
    QTest::addColumn<Report>("report");
    QTest::addColumn<bool>("is");
    const auto add = [](const char *name, const QString &prompt, Report report, bool is) {
        QTest::newRow(name) << prompt << report << is;
    };
    add("alone", u"/highraven-summary"_s, Report::Summary, true);
    add("with space and more", u"  /highraven-summary please\n"_s, Report::Summary, true);
    add("the end of that", u"/highraven-summary Stop "_s, Report::None, true);
    add("the progress", u"/highraven-progress"_s, Report::Progress, true);
    add("the progress at an interval", u"/highraven-progress\n5m"_s, Report::Progress, true);
    add("the end of the progress", u"/highraven-progress stop"_s, Report::None, true);
    add("the window", u"/highraven-open"_s, Report::None, true);
    add("another", u"/highraven-summary2"_s, Report::None, false);
    add("another that stops", u"/deploy stop"_s, Report::None, false);
    add("talked about", u"run /highraven-summary"_s, Report::None, false);
    add("nothing", QString(), Report::None, false);
}

void ClaudeAdapterTest::ourSkill()
{
    QFETCH(QString, prompt);
    QFETCH(Report, report);
    QFETCH(bool, is);
    const auto read = readAgentEvent(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, prompt}}));
    QCOMPARE(read->report, report);
    QCOMPARE(read->isForReport, is);
    QCOMPARE(read->event.forReport, is);
    if (is)
        QCOMPARE(read->event.title, QString());
}

// What our own commands hand over goes through the same door.
void ClaudeAdapterTest::commands()
{
    SessionCommand command;
    command.agent = u"claude"_s;
    command.sessionId = u"s1"_s;
    command.folder = u"/work/shop"_s;
    command.summary = u"The cart works;\n tests are left in /home/someone/shop/tests"_s;
    const HandOver made = command.handOver();
    QVERIFY(isEventId(made.id));
    QVERIFY(made.id != command.handOver().id);
    const auto handed = HandOver::fromJson(made.toJson());
    QVERIFY(handed);
    auto read = readAgentEvent(*handed);
    QVERIFY(read);
    QCOMPARE(read->event.type, EventType::Summary);
    QCOMPARE(read->event.sessionKey(), u"claude:s1"_s);
    QCOMPARE(read->event.summary, u"The cart works;\ntests are left in tests"_s);
    QCOMPARE(read->event.summarySource, SummarySource::Manual);

    command.summary.clear();
    QVERIFY(!readAgentEvent(command.handOver()));
    command.pullRequests = {u"https://github.com/example/shop/pull/3"_s};
    read = readAgentEvent(command.handOver());
    QCOMPARE(read->event.type, EventType::PullRequestLink);
    QCOMPARE(read->event.prUrls, command.pullRequests);
}

// What our mod says is no event, only what the session does now.
void ClaudeAdapterTest::theModsState()
{
    const auto state = [](const char *status) {
        const auto read =
            readAgentEvent(hook(1, kModState, {{"status"_L1, QLatin1StringView(status)}}));
        return read ? read->sessionState : std::nullopt;
    };
    QVERIFY(state("busy") == ListedSession::Works);
    QVERIFY(state("waiting") == ListedSession::Waits);
    QVERIFY(state("idle") == ListedSession::Other);
    QVERIFY(state("a word of the future") == ListedSession::Other);
    QVERIFY(!readAgentEvent(hook(1, u"Stop"_s))->sessionState);
}

void ClaudeAdapterTest::theModsDetails()
{
    const auto details = [](const QJsonObject &input) {
        return readAgentEvent(hook(1, kModDetails, input));
    };
    auto read = details(
        {{"cache"_L1, QJsonObject{{"until"_L1, qint64(1798284772439)}, {"tokens"_L1, 40656}}}});
    QVERIFY(read);
    QCOMPARE(read->event.type, EventType::Details);
    QCOMPARE(read->event.sessionKey(), u"claude:s1"_s);
    QCOMPARE(read->event.cache->until.time_since_epoch().count(), 1798284772439);
    QCOMPARE(read->event.cache->tokens, 40656);
    QVERIFY(!details({}));
    QVERIFY(!details({{"cache"_L1, QJsonObject{{"tokens"_L1, 5}}}}));

    // What Claude wrote of the task may name a file or hold a key, as any other text.
    read = details({{"agent_id"_L1, "a2"_L1},
                    {"task"_L1, "Read /Users/me/shop/cart.ts\nwith API_KEY=abcdefgh12345678"_L1},
                    {"parent_id"_L1, "a1"_L1}});
    QVERIFY(read);
    QCOMPARE(read->event.subagentId, u"a2"_s);
    QCOMPARE(read->event.subagentParent, u"a1"_s);
    QVERIFY2(read->event.subagentTask.startsWith("Read cart.ts"_L1),
             qPrintable(read->event.subagentTask));
    QVERIFY(!read->event.subagentTask.contains("abcdefgh"_L1));
    QVERIFY(!details({{"agent_id"_L1, "a2"_L1}}));
}

void ClaudeAdapterTest::theModsProgress()
{
    const auto progress = [](const QJsonObject &input) {
        return readAgentEvent(hook(1, kModProgress, input));
    };
    const qint64 until = 1798284772439;
    QJsonObject input{{"text"_L1, u"65% · 13/20 · 45m left · Accounts page"_s},
                      {"every_seconds"_L1, 600},
                      {"until"_L1, until}};
    auto read = progress(input);
    QVERIFY(read && read->ownReports);
    QCOMPARE(read->event.type, EventType::ProgressReport);
    QCOMPARE(read->event.sessionKey(), u"claude:s1"_s);
    QCOMPARE(read->event.progress->percent, 65);
    QCOMPARE(read->event.progress->etaSeconds, 45 * 60);
    QCOMPARE(read->event.progress->now, u"Accounts page"_s);
    QCOMPARE(read->event.progress->everySeconds, 600);
    QCOMPARE(read->event.progress->until.time_since_epoch().count(), until);

    // None comes before the session works again, so none is announced.
    input.insert("paused"_L1, true);
    read = progress(input);
    QCOMPARE(read->event.progress->everySeconds, 0);
    QVERIFY(!isSet(read->event.progress->until));
    QVERIFY(read->ownReports->isPaused);
    QCOMPARE(read->ownReports->everySeconds, 600);

    // The end has no report. Neither has an answer without a number.
    read = progress({{"ended"_L1, true}});
    QVERIFY(read && read->ownReports->ends);
    QVERIFY(!read->event.progress);
    QVERIFY(!progress({{"text"_L1, "I cannot say"_L1}, {"every_seconds"_L1, 600}})->event.progress);
}

void ClaudeAdapterTest::theModsSummary()
{
    QJsonObject input{{"text"_L1, u"Moving the shop: 4 of 9 pages are done.\n- Now: tests"_s},
                      {"every_seconds"_L1, 600}};
    auto read = readAgentEvent(hook(1, kModSummary, input));
    QVERIFY(read && read->ownReports);
    QCOMPARE(read->ownReports->of, Report::Summary);
    QCOMPARE(read->event.type, EventType::Summary);
    QCOMPARE(read->event.summarySource, SummarySource::Manual);
    QVERIFY(read->event.summary.startsWith("Moving the shop: 4 of 9 pages are done.\n"_L1));
    QCOMPARE(read->event.everySeconds, 600);

    input.insert("paused"_L1, true);
    read = readAgentEvent(hook(2, kModSummary, input));
    QCOMPARE(read->event.everySeconds, 0);
    QCOMPARE(read->ownReports->everySeconds, 600);

    read = readAgentEvent(hook(3, kModSummary, {{"ended"_L1, true}}));
    QVERIFY(read && read->ownReports->ends);
    QVERIFY(read->event.summary.isEmpty());
}

// Beside the model in the hooks of tools and at the end of a turn.
void ClaudeAdapterTest::theEffort()
{
    QJsonObject input{{"model"_L1, "claude-opus-5-6"_L1},
                      {"effort"_L1, QJsonObject{{"level"_L1, "high"_L1}}}};
    auto read = readAgentEvent(hook(1, u"Stop"_s, input));
    QCOMPARE(read->effort, u"high"_s);
    QVERIFY(read->event.subagentEffort.isEmpty());
    input.insert("agent_id"_L1, "a1"_L1);
    read = readAgentEvent(hook(1, u"SubagentStop"_s, input));
    QCOMPARE(read->event.subagentEffort, u"high"_s);
}

QTEST_GUILESS_MAIN(ClaudeAdapterTest)
#include "tst_claudeadapter.moc"
