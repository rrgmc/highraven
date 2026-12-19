// Sessions of Codex through Reporter's queues: what a hook alone does not say.
#include "QueueFixture.h"
#include "reporter/SessionQueues.h"

#include <QJsonArray>
#include <QTest>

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
    void anotherPromptEndsIt();
    void aQuestionIsSaidAgain();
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
    m_queues = std::make_unique<SessionQueues>(
        m_fixture->paths, m_fixture->config, m_fixture->cache, m_fixture->sink, nullptr, m_options);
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
    QCOMPARE(last().needs->message, u"Merge it now?"_s);

    take(5, "UserPromptSubmit", {{"prompt"_L1, "<send_user_message_question_reply>Yes"_L1}});
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end"_s);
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
    QCOMPARE(last().needs->message, u"Merge it now?"_s);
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

// An approval in between hides it, and is over with the tool's end.
void CodexSessionsTest::aQuestionIsSaidAgain()
{
    take(1, "PreToolUse", kQuestion);
    take(2, "PermissionRequest", tool("Bash"));
    take(3, "PostToolUse", tool("Bash"));
    take(4, "PostToolUse", tool("Bash"));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"input.required input.required input.required"_s);
    QCOMPARE(m_fixture->sink.events[1].needs->reason, u"approval"_s);
    QCOMPARE(last().needs->reason, u"question"_s);
    QCOMPARE(last().needs->message, u"Merge it now?"_s);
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
