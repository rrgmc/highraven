// Sessions of Codex through Watcher's queues: what a hook alone does not say.
#include "QueueFixture.h"
#include "collector/SessionTimeline.h"
#include "support/Wait.h"
#include "watcher/SessionQueues.h"

#include <QJsonArray>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr auto kNever = 60s;

QJsonObject tool(const char *name, const QJsonObject &input = {}, const char *response = "")
{
    return {{"tool_name"_L1, QLatin1StringView(name)},
            {"tool_input"_L1, input},
            {"tool_response"_L1, QLatin1StringView(response)}};
}

// Of a command line.
QJsonObject command(const char *line)
{
    return tool("Bash", {{"command"_L1, QLatin1StringView(line)}});
}

const QJsonObject kQuestion =
    tool("request_user_input_async",
         {{"questions"_L1, QJsonArray{QJsonObject{{"question"_L1, "Merge it now?"_L1}}}}});

QByteArray turn(const char *reviewer)
{
    return QByteArray(R"({"type":"turn_context","payload":{"approvals_reviewer":")") + reviewer +
           "\"}}\n";
}

QByteArray failure(const char *turn)
{
    return QByteArray(R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":")") +
           turn + R"(","error":{"message":"no more"}}})" + "\n";
}

QByteArray tokens(int input, int cached, int output)
{
    const QByteArray use = R"({"input_tokens":)" + QByteArray::number(input) +
                           R"(,"cached_input_tokens":)" + QByteArray::number(cached) +
                           R"(,"output_tokens":)" + QByteArray::number(output) + "}";
    return R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":)" +
           use + R"(,"last_token_usage":)" + use + R"(,"model_context_window":258400}}})" + "\n";
}

} // namespace

class CodexSessionsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void aWholeTurn();
    void aQuestionStaysOpen();
    void aQuestionAfterTheTurn();
    void aQuestionInTheReply();
    void anotherPromptEndsIt();
    void anApprovalBesideAQuestion();
    void aToolBesideAnApproval();
    void twoApprovalsAtOnce();
    void aDeclinedApproval();
    void approvalsOfSubagents();
    void repeats();
    void ourSkills();
    void ourSkillInARunningTurn();
    void aGoalAfterOurSkill();
    void ourSkillAgain();
    void saysWhatCodexCanReport();
    void linksBesideAQuestion();
    void aQuestionAcrossARestart();
    void breakingOffEndsAQuestion();
    void approvalsOfAModel();
    void approvalsWithoutATranscript();
    void aTurnThatFailed();
    void aRequestTriedAgain();
    void anErrorAfterTheEnd();
    void aTurnBrokenOff();
    void compacting();

private:
    static QJsonObject in(const char *turn, const char *name = "", const char *text = "")
    {
        QJsonObject input{{"turn_id"_L1, QLatin1StringView(turn)}};
        if (*name)
            input.insert(QLatin1StringView(name), QLatin1StringView(text));
        return input;
    }
    static QJsonObject asks(const char *turn, const char *text) { return in(turn, "prompt", text); }
    static QJsonObject says(const char *turn, const char *text)
    {
        return in(turn, "last_assistant_message", text);
    }
    const CachedSession *cached() const { return m_fixture->cache.find(u"codex:s1"_s); }
    void start();
    void take(int number, const char *name, QJsonObject input = {})
    {
        input.insert("transcript_path"_L1, m_fixture->at(u"t.jsonl"_s));
        // A second apart, as the collector would see them.
        m_queues->take(
            codexHook(number, QString::fromLatin1(name), input, u"s1"_s, kMorning.addSecs(number)));
    }
    void transcript(const QByteArray &text, QIODevice::OpenMode mode = QIODevice::Append)
    {
        m_fixture->write(u"t.jsonl"_s, text, mode);
    }
    QString sent() const { return m_fixture->sink.types(); }
    const Event &last() const { return m_fixture->sink.events.last(); }
    // What the collector makes of it, with the events as they go over the wire.
    Session session() const
    {
        SessionTimeline timeline;
        for (const Event &event : m_fixture->sink.events) {
            Event sent = event;
            sent.machine = u"laptop"_s;
            const auto read = Event::fromJson(sent.toJson());
            if (!read)
                qFatal("the collector refuses it");
            timeline.apply(*read, {});
        }
        return timeline.session();
    }
    QString state() const { return toText(session().state); }
    QString asksMe() const
    {
        const Session now = session();
        return now.state == SessionState::NeedsInput && now.needs ? now.needs->message : QString();
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<SessionQueues> m_queues;
    SessionQueues::Options m_options;
};

void CodexSessionsTest::init()
{
    m_queues.reset();
    m_fixture = std::make_unique<QueueFixture>();
    m_options = {};
    m_options.hold = 1ms;
    m_options.transcriptWait = 40ms;
    m_options.askForRemote = [](const QString &) { return std::optional(QString()); };
    start();
}

void CodexSessionsTest::start()
{
    m_queues =
        std::make_unique<SessionQueues>(m_fixture->paths, m_fixture->config, m_fixture->cache,
                                        m_fixture->sink, nullptr, &m_fixture->accounts, m_options);
}

void CodexSessionsTest::aWholeTurn()
{
    m_options.transcriptWait = kNever;
    start();
    transcript(turn("user"));
    take(1, "SessionStart", {{"source"_L1, "startup"_L1}, {"model"_L1, "gpt-x"_L1}});
    take(2, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}, {"model"_L1, "gpt-x"_L1}});
    take(3, "PermissionRequest", tool("Bash"));
    take(4, "PostToolUse", tool("Bash"));
    QTRY_VERIFY(m_queues->isIdle());
    take(5, "Stop", {{"last_assistant_message"_L1, "It is fixed."_L1}, {"model"_L1, "gpt-x"_L1}});
    QTest::qWait(60);
    QVERIFY(!m_queues->isIdle()); // its last reply is not there yet
    transcript(tokens(100, 60, 10));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"session.start turn.start input.required tool.end turn.end"_s);
    QVERIFY(!last().needs);
    QVERIFY(last().tokens);
    QCOMPARE(last().tokens->input, 40);
    QCOMPARE(last().tokens->cacheRead, 60);
    QCOMPARE(last().tokens->output, 10);
    QCOMPARE(last().tokens->context, 100);
    QCOMPARE(last().tokens->window, 258400);
    QCOMPARE(last().tokens->model, u"gpt-x"_s);
}

// The tool returns at once, and the agent works on. What it does meanwhile would end the wait.
void CodexSessionsTest::aQuestionStaysOpen()
{
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "PreToolUse", kQuestion);
    take(3, "PostToolUse", kQuestion);
    take(4, "PostToolUse", tool("Bash"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(asksMe(), u"Merge it now?"_s);

    take(5, "UserPromptSubmit", {{"prompt"_L1, "<send_user_message_question_reply>Yes"_L1}});
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
    take(6, "PostToolUse", tool("Bash"));
    take(7, "Stop", {{"last_assistant_message"_L1, "Merged."_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(),
             u"turn.start input.required tool.end turn.end"_s); // one sign of life is enough
    QVERIFY(!last().needs);                                     // it was answered
}

void CodexSessionsTest::aQuestionAfterTheTurn()
{
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "PreToolUse", kQuestion);
    take(3, "Stop", {{"last_assistant_message"_L1, "Shall I also tidy up?"_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required turn.end"_s);
    QVERIFY(last().needs);
    QVERIFY(!last().needs->canWait); // the turn is over, so now nothing goes on without it
    QCOMPARE(asksMe(), u"Merge it now?"_s);
    take(4, "UserPromptSubmit", {{"prompt"_L1, "<send_user_message_question_reply>Yes"_L1}});
    take(5, "Stop", {{"last_assistant_message"_L1, "Merged."_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required turn.end tool.end turn.end"_s);
    QVERIFY(!last().needs);
}

void CodexSessionsTest::anotherPromptEndsIt()
{
    take(1, "PreToolUse", kQuestion);
    take(2, "UserPromptSubmit", {{"prompt"_L1, "Never mind, do this"_L1}});
    take(60, "PostToolUse", tool("Bash"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"input.required turn.start tool.end"_s);
}

void CodexSessionsTest::aQuestionInTheReply()
{
    const QJsonObject asks{{"last_assistant_message"_L1, "Fixed it. Shall I push it?"_L1}};
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "Stop", asks);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(asksMe(), u"Shall I push it?"_s);
    QVERIFY(session().mayNeedInput()); // it is only read from the text
    QVERIFY(last().origin == EventOrigin::Text);
    // One that the agent asked itself is certain, whatever the reply says.
    take(3, "UserPromptSubmit", {{"prompt"_L1, "Yes"_L1}});
    take(4, "PreToolUse", kQuestion);
    take(5, "Stop", asks);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(asksMe(), u"Merge it now?"_s);
    QVERIFY(!session().mayNeedInput());
}

void CodexSessionsTest::anApprovalBesideAQuestion()
{
    transcript(turn("user"));
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "PreToolUse", kQuestion);
    take(3, "PermissionRequest", command("make"));
    take(4, "PostToolUse", command("make"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required input.required"_s);
    QCOMPARE(asksMe(), u"Merge it now?"_s);
    take(5, "UserPromptSubmit", {{"prompt"_L1, "<send_user_message_question_reply>Yes"_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"working"_s);
}

// Codex runs the calls of one reply side by side.
void CodexSessionsTest::aToolBesideAnApproval()
{
    transcript(turn("user") + tokens(50, 0, 5));
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "PermissionRequest", command("make install"));
    take(3, "PostToolUse", command("git status"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(state(), u"needs_input"_s);
    take(4, "PostToolUse", command("make install"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
}

void CodexSessionsTest::twoApprovalsAtOnce()
{
    transcript(turn("user"));
    take(1, "PermissionRequest", command("make install"));
    take(2, "PermissionRequest", command("git push"));
    take(3, "PostToolUse", command("git push"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"needs_input"_s);
    take(4, "PostToolUse", command("make install"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"working"_s);
}

// Nothing says so but that the model goes on.
void CodexSessionsTest::aDeclinedApproval()
{
    transcript(turn("user"));
    take(1, "PermissionRequest", command("make install"));
    take(2, "PostToolUse", command("git status")); // of the same reply
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"needs_input"_s);
    transcript(tokens(100, 60, 10));
    take(3, "PostToolUse", command("ls"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);

    transcript(tokens(200, 160, 20));
    take(4, "PermissionRequest", command("make install"));
    transcript(tokens(300, 260, 30));
    take(5, "Stop", {{"last_assistant_message"_L1, "Then not."_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"finished"_s);
}

void CodexSessionsTest::approvalsOfSubagents()
{
    const auto of = [](QJsonObject input, const char *subagent) {
        input.insert("agent_id"_L1, QLatin1StringView(subagent));
        return input;
    };
    transcript(turn("user"));
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "SubagentStart", of({}, "a1"));
    take(3, "PermissionRequest", of(command("make"), "a1"));
    take(4, "PostToolUse", command("git status")); // the session's own
    take(5, "PostToolUse", of(command("git status"), "a2"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"needs_input"_s);
    take(6, "PostToolUse", of(command("make"), "a1"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"working"_s);
}

// The desktop app was reported to send old ones again, each with a call of its hook.
void CodexSessionsTest::repeats()
{
    const auto in = [](QJsonObject input, const char *turn) {
        input.insert("turn_id"_L1, QLatin1StringView(turn));
        return input;
    };
    transcript(turn("user"));
    take(1, "UserPromptSubmit", in({{"prompt"_L1, "Fix it"_L1}}, "t1"));
    take(2, "Stop", in({}, "t1"));
    take(3, "UserPromptSubmit", in({{"prompt"_L1, "And now this"_L1}}, "t2"));
    take(4, "Stop", in({}, "t1"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(last().turnId, u"t1"_s);
    QCOMPARE(state(), u"working"_s);
    take(5, "Stop", in({}, "t2"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(state(), u"finished"_s);
}

void CodexSessionsTest::ourSkills()
{
    transcript(turn("user"));
    take(1, "UserPromptSubmit", asks("t1", "Fix it"));
    take(2, "Stop", says("t1", "Done."));
    take(3, "UserPromptSubmit", asks("t2", "$highraven-summary"));
    take(4, "Stop", says("t2", "The cart works.\nTests next."));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end turn.start turn.end summary"_s);
    QCOMPARE(last().summary, u"The cart works. Tests next."_s);
    QVERIFY(last().summarySource == SummarySource::Manual);
    QCOMPARE(state(), u"finished"_s);
    QCOMPARE(cached()->prompts, QStringList(u"Fix it"_s));
    QCOMPARE(cached()->reply, u"Done."_s);
    take(5, "UserPromptSubmit", asks("t3", "$highraven-progress"));
    take(6, "Stop", says("t3", "Steps: 3/4  \nNow: Tests"));
    // Another tool's hook had the turn go on, so it ends twice.
    take(7, "Stop", says("t3", "Steps: 4/4"));
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(sent().endsWith(u"summary turn.start turn.end progress turn.end"_s));
    QCOMPARE(cached()->progress->percent.value_or(-1), 75);
}

// Codex puts it into the turn that runs, whose reply is then that of the work.
void CodexSessionsTest::ourSkillInARunningTurn()
{
    transcript(turn("user"));
    take(1, "UserPromptSubmit", asks("t1", "Fix it"));
    take(20, "UserPromptSubmit", asks("t1", "$highraven-summary"));
    take(40, "Stop", says("t1", "It is fixed."));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end"_s); // so soon it is no news that it works
    for (const Event &event : std::as_const(m_fixture->sink.events))
        QVERIFY(!event.forReport); // all of it is work
    QCOMPARE(state(), u"finished"_s);
    QCOMPARE(cached()->prompts, QStringList(u"Fix it"_s));
    QCOMPARE(cached()->reply, u"It is fixed."_s);
    // A question that is still open stays so.
    take(41, "UserPromptSubmit", asks("t2", "Go on"));
    QJsonObject question = kQuestion;
    question.insert("turn_id"_L1, "t2"_L1);
    take(42, "PreToolUse", question);
    take(43, "UserPromptSubmit", asks("t2", "$highraven-progress"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(asksMe(), u"Merge it now?"_s);
}

// Its turns begin without a prompt.
void CodexSessionsTest::aGoalAfterOurSkill()
{
    transcript(turn("user"));
    take(1, "UserPromptSubmit", asks("t1", "$highraven-summary"));
    take(2, "Stop", says("t1", "The cart works."));
    take(3, "Stop", says("t2", "The tests work too. Shall I push?"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end summary turn.end"_s);
    QCOMPARE(cached()->reply, u"The tests work too. Shall I push?"_s);
    QCOMPARE(asksMe(), u"Shall I push?"_s);
    // Typed into such a turn it is no report either.
    QJsonObject call = tool("Bash");
    call.insert("turn_id"_L1, "t3"_L1);
    take(20, "PostToolUse", call);
    take(21, "UserPromptSubmit", asks("t3", "$highraven-summary"));
    take(22, "Stop", says("t3", "Pushed."));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent().count("summary"_L1), 1);
    QCOMPARE(cached()->reply, u"Pushed."_s);
}

// The desktop app can send an old prompt again, and its end.
void CodexSessionsTest::ourSkillAgain()
{
    transcript(turn("user"));
    take(1, "UserPromptSubmit", asks("t1", "$highraven-summary"));
    take(2, "Stop", says("t1", "The cart works."));
    take(3, "UserPromptSubmit", asks("t1", "$highraven-summary"));
    take(4, "Stop", says("t1", "The cart works."));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent().count("summary"_L1), 1);
    QCOMPARE(state(), u"finished"_s);
}

void CodexSessionsTest::saysWhatCodexCanReport()
{
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}}); // its start was missed
    take(2, "PreToolUse", kQuestion);
    QTRY_VERIFY(m_queues->isIdle());
    const QList<Event> &events = m_fixture->sink.events;
    QCOMPARE(events.size(), 2);
    QVERIFY(events[0].capabilities);
    const Capabilities can = *events[0].capabilities;
    QVERIFY(can.approval == Capabilities::Wait::Announced);
    QVERIFY(can.question == Capabilities::Wait::Announced);
    QVERIFY(can.tokens == Capabilities::TokenUse::Totals);
    QVERIFY(can.contextWindow && can.subagents && can.sessionEnd);
    QVERIFY(!can.background);
    QVERIFY(!events[1].capabilities);

    SessionCache again(m_fixture->paths); // and not again after a restart
    again.load(QDateTime::currentDateTimeUtc(), nullptr);
    QVERIFY(again.find(u"codex:s1"_s)->capabilities == can);

    m_queues->take(hook(3, u"UserPromptSubmit"_s, {}, u"c1"_s));
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(!last().capabilities); // Claude Code reports everything
    QVERIFY(last().confidence == Confidence::Announced);
}

void CodexSessionsTest::linksBesideAQuestion()
{
    take(1, "PreToolUse", kQuestion);
    take(2, "PostToolUse",
         tool("Bash", {{"command"_L1, "gh pr create --fill"_L1}},
              "https://github.com/example/shop/pull/3\n"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"input.required pr.link"_s);
    QCOMPARE(last().prUrls, QStringList{u"https://github.com/example/shop/pull/3"_s});
}

void CodexSessionsTest::aQuestionAcrossARestart()
{
    take(1, "PreToolUse", kQuestion);
    QTRY_VERIFY(m_queues->isIdle());
    const CachedSession *before = m_fixture->cache.find(u"codex:s1"_s);
    QVERIFY(before && before->questionOpen);
    SessionCache again(m_fixture->paths);
    again.load(QDateTime::currentDateTimeUtc(), nullptr);
    const CachedSession *after = again.find(u"codex:s1"_s);
    QVERIFY(after);
    QVERIFY(after->questionOpen);
    QCOMPARE(after->question, u"Merge it now?"_s);
}

void CodexSessionsTest::breakingOffEndsAQuestion()
{
    take(1, "PreToolUse", kQuestion);
    take(2, "Interrupt");
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"input.required turn.end"_s);
    QVERIFY(!last().needs);
}

void CodexSessionsTest::approvalsOfAModel()
{
    transcript(turn("user") + turn("auto_review"));
    take(1, "PermissionRequest", tool("Bash"));
    take(2, "PostToolUse", tool("Bash"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"tool.end"_s); // nobody has to do anything
    transcript(turn("user"));
    take(3, "PermissionRequest", tool("Bash"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"tool.end input.required"_s);
}

void CodexSessionsTest::approvalsWithoutATranscript()
{
    take(1, "PermissionRequest", tool("Bash")); // the file is missing
    m_queues->take(codexHook(2, u"PermissionRequest"_s, tool("Bash"), u"s2"_s));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"input.required"_s);
    QCOMPARE(m_fixture->sink.types(u"s2"_s), u"input.required"_s);
}

void CodexSessionsTest::aTurnThatFailed()
{
    m_options.transcriptWait = kNever;
    start();
    transcript(turn("user"));
    const QJsonObject failed{{"status"_L1, "failed"_L1}, {"turn_id"_L1, "t1"_L1}};
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "PostModelRequest", failed);
    QTest::qWait(60);
    QCOMPARE(sent(), u"turn.start"_s); // perhaps it is tried again
    transcript(failure("t1"));
    QTRY_COMPARE(sent(), u"turn.start turn.error"_s);
    take(3, "PostModelRequest", failed); // of the try before
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.error"_s);
}

void CodexSessionsTest::aRequestTriedAgain()
{
    transcript(turn("user") + failure("t0"));
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "PostModelRequest", {{"status"_L1, "failed"_L1}, {"turn_id"_L1, "t1"_L1}});
    take(3, "PostToolUse", tool("Bash"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start tool.end"_s);
}

// Its hook is the one that the session does not wait for.
void CodexSessionsTest::anErrorAfterTheEnd()
{
    transcript(failure("t1"));
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "SessionEnd", {{"reason"_L1, "other"_L1}});
    take(3, "PostModelRequest", {{"status"_L1, "failed"_L1}, {"turn_id"_L1, "t1"_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start session.end"_s);
}

void CodexSessionsTest::aTurnBrokenOff()
{
    m_options.transcriptWait = kNever;
    start();
    transcript(turn("user"));
    take(1, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    take(2, "Interrupt"); // before any reply, which would never come
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start turn.end"_s);
    QCOMPARE(last().stopReason, u"cancelled"_s);
}

void CodexSessionsTest::compacting()
{
    take(1, "PreCompact", {{"trigger"_L1, "auto"_L1}});
    take(2, "PostCompact", {{"trigger"_L1, "auto"_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"context.compact"_s);
}

QTEST_GUILESS_MAIN(CodexSessionsTest)
#include "tst_codexsessions.moc"
