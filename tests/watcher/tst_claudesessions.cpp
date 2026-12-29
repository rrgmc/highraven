// Sessions of Claude Code through Watcher's queues: the turns that end without a hook.
#include "QueueFixture.h"
#include "collector/SessionTimeline.h"
#include "support/Wait.h"
#include "watcher/BrokenTurns.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/SessionQueues.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

QByteArray line(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

// A line of the conversation, `second` seconds after the morning began.
QJsonObject said(const char *role, int second, const QJsonValue &content)
{
    return {
        {"type"_L1, QLatin1StringView(role)},
        {"isSidechain"_L1, false},
        {"timestamp"_L1, kMorning.addSecs(second).toString(Qt::ISODateWithMs)},
        {"message"_L1, QJsonObject{{"content"_L1, content}, {"role"_L1, QLatin1StringView(role)}}}};
}

QJsonArray text(const char *text)
{
    return {QJsonObject{{"type"_L1, "text"_L1}, {"text"_L1, QLatin1StringView(text)}}};
}

QByteArray brokenOff(int second)
{
    return line(said("user", second, text("[Request interrupted by user]")));
}

// What Claude Code writes behind anything else.
QByteArray others()
{
    return line({{"type"_L1, "queue-operation"_L1}, {"operation"_L1, "remove"_L1}}) +
           line({{"type"_L1, "last-prompt"_L1}, {"lastPrompt"_L1, "Fix it"_L1}}) +
           line({{"type"_L1, "bridge-session"_L1}, {"bridgeSessionId"_L1, ""_L1}});
}

} // namespace

class ClaudeSessionsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void aTurnBrokenOff();
    void theHookOfAStop();
    void aFailedCallEndsAWait();
    void aDeclinedApproval();
    void theTurnBefore();
    void whatIsNoBreak_data();
    void whatIsNoBreak();
    void aCommandAfterIt();
    void whyItStopped_data();
    void whyItStopped();
    void withoutALine();
    void aForkCountsItsOwnReplies();
    void theAppsTitle();

private:
    void watch();
    void take(int second, const char *name, QJsonObject input = {})
    {
        input.insert("transcript_path"_L1, m_fixture->at(u"t.jsonl"_s));
        m_queues->take(
            hook(second, QString::fromLatin1(name), input, u"s1"_s, kMorning.addSecs(second)));
    }
    void prompt(int second)
    {
        take(second, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
        transcript(line(said("user", second, "Fix it"_L1)));
    }
    void transcript(const QByteArray &lines)
    {
        m_fixture->write(u"t.jsonl"_s, lines, QIODevice::Append);
    }
    QString sent() const { return m_fixture->sink.types(); }
    const Event &last() const { return m_fixture->sink.events.last(); }
    const CachedSession *cached() const { return m_fixture->cache.find(u"claude:s1"_s); }
    QString state() const { return toText(session().state); }
    Session session() const
    {
        SessionTimeline timeline;
        for (const Event &event : m_fixture->sink.events) {
            const auto read = Event::fromJson(event.toJson());
            if (!read)
                qFatal("the collector refuses it");
            timeline.apply(*read, {});
        }
        return timeline.session();
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<SessionQueues> m_queues;
    std::unique_ptr<BrokenTurns> m_brokenTurns;
};

void ClaudeSessionsTest::init()
{
    m_brokenTurns.reset();
    m_queues.reset();
    m_fixture = std::make_unique<QueueFixture>();
    SessionQueues::Options options;
    options.hold = 1ms;
    options.transcriptWait = 40ms;
    options.askForRemote = [](const QString &) { return std::optional(QString()); };
    m_queues =
        std::make_unique<SessionQueues>(m_fixture->paths, m_fixture->config, m_fixture->cache,
                                        m_fixture->sink, nullptr, &m_fixture->accounts, options);
}

void ClaudeSessionsTest::watch()
{
    BrokenTurns::Options options;
    options.least = 20ms;
    options.most = 20ms;
    options.settle = 0ms;
    m_brokenTurns = std::make_unique<BrokenTurns>(m_fixture->cache, *m_queues, options);
    m_brokenTurns->start();
}

void ClaudeSessionsTest::aTurnBrokenOff()
{
    watch();
    prompt(1);
    QTRY_COMPARE(sent(), u"turn.start"_s);
    QCOMPARE(state(), u"working"_s);
    transcript(line(said("assistant", 2, text("I look at it."))) + others());
    QTest::qWait(60);
    QCOMPARE(sent(), u"turn.start"_s);
    transcript(brokenOff(5) + others());
    QTRY_COMPARE(sent(), u"turn.start turn.end"_s);
    QCOMPARE(last().stopReason, u"cancelled"_s);
    QVERIFY(last().origin == EventOrigin::Text);
    // When I stopped it, not when it was found or when the file changed last.
    QVERIFY(last().time ==
            Time(std::chrono::milliseconds(kMorning.addSecs(5).toMSecsSinceEpoch())));
    QCOMPARE(state(), u"finished"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(!cached()->openTurn); // once only
    // It goes on as any other.
    prompt(9);
    QTRY_COMPARE(sent(), u"turn.start turn.end turn.start"_s);
    QCOMPARE(state(), u"working"_s);
}

// The hook is there before the transcript is looked at, and then the line in it is no second end.
void ClaudeSessionsTest::theHookOfAStop()
{
    watch();
    prompt(1);
    take(5, "Interrupt", {{"source"_L1, "user"_L1}, {"reason"_L1, "stop"_L1}});
    transcript(brokenOff(5) + others());
    QTRY_COMPARE(sent(), u"turn.start turn.end"_s);
    QCOMPARE(last().stopReason, u"cancelled"_s);
    QVERIFY(last().origin == EventOrigin::Hook);
    QCOMPARE(state(), u"finished"_s);
    QTest::qWait(60);
    QCOMPARE(sent(), u"turn.start turn.end"_s);
}

void ClaudeSessionsTest::aFailedCallEndsAWait()
{
    prompt(1);
    take(2, "PermissionRequest", {{"tool_name"_L1, "Bash"_L1}});
    QTRY_COMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(state(), u"needs_input"_s);
    take(5, "PostToolUseFailure", {{"tool_name"_L1, "Bash"_L1}, {"error"_L1, "Exit code 1"_L1}});
    QTRY_COMPARE(sent(), u"turn.start input.required tool.end"_s);
    QCOMPARE(state(), u"working"_s);
}

// Esc at an approval: the session would seem to wait for me until its next event.
void ClaudeSessionsTest::aDeclinedApproval()
{
    watch();
    prompt(1);
    take(2, "PermissionRequest", {{"tool_name"_L1, "Bash"_L1}});
    QTRY_COMPARE(sent(), u"turn.start input.required"_s);
    QCOMPARE(state(), u"needs_input"_s);
    const QJsonArray declined{QJsonObject{{"type"_L1, "tool_result"_L1}, {"is_error"_L1, true}}};
    transcript(line(said("user", 4, declined)) +
               line(said("user", 4, text("[Request interrupted by user for tool use]"))) +
               others());
    QTRY_COMPARE(sent(), u"turn.start input.required turn.end"_s);
    QCOMPARE(state(), u"finished"_s);
}

// The line of an earlier break is still the last step when the next prompt is not written yet.
void ClaudeSessionsTest::theTurnBefore()
{
    transcript(brokenOff(1) + others());
    take(2, "UserPromptSubmit", {{"prompt"_L1, "Fix it"_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    watch();
    QTest::qWait(100);
    QCOMPARE(sent(), u"turn.start"_s);
}

void ClaudeSessionsTest::whatIsNoBreak_data()
{
    QTest::addColumn<QByteArray>("after");
    QTest::newRow("a reply") << line(said("assistant", 6, text("I go on.")));
    QTest::newRow("a prompt") << line(said("user", 6, "Do that first"_L1));
    QTest::newRow("its own prompt")
        << line(said("user", 6, "<task-notification>done</task-notification>"_L1));
    QTest::newRow("the app's word of CI") << line(said("user", 6, "<ci-monitor-event>done"_L1));
    const QJsonArray result{QJsonObject{{"type"_L1, "tool_result"_L1}, {"content"_L1, "ok"_L1}}};
    QTest::newRow("a tool's result") << line(said("user", 6, result));
}

// The session went on, and its hook comes later, or not at all.
void ClaudeSessionsTest::whatIsNoBreak()
{
    QFETCH(QByteArray, after);
    prompt(1);
    QTRY_VERIFY(m_queues->isIdle());
    transcript(brokenOff(5) + others() + after + others());
    watch();
    QTest::qWait(100);
    QCOMPARE(sent(), u"turn.start"_s);
    QVERIFY(cached()->openTurn);
}

void ClaudeSessionsTest::aCommandAfterIt()
{
    prompt(1);
    QTRY_VERIFY(m_queues->isIdle());
    QJsonObject note = said("user", 7, "Not for the model"_L1);
    note.insert("isMeta"_L1, true);
    QJsonObject subagents = said("assistant", 7, text("Found it."));
    subagents.insert("isSidechain"_L1, true);
    transcript(brokenOff(5) + line(note) + line(subagents) +
               line(said("user", 7, "<command-name>/model</command-name>"_L1)) + others());
    watch();
    QTRY_COMPARE(sent(), u"turn.start turn.end"_s);
}

namespace
{

// What Claude Code writes in place of a reply when a request failed for good.
QJsonObject failed(int second, const char *error, const QJsonObject &limits = {})
{
    QJsonObject object = said("assistant", second, text("You've hit your limit"));
    QJsonObject message = object["message"_L1].toObject();
    message.insert("model"_L1, "<synthetic>"_L1);
    message.insert("usage"_L1, QJsonObject{{"input_tokens"_L1, 0}, {"output_tokens"_L1, 0}});
    object.insert("message"_L1, message);
    object.insert("isApiErrorMessage"_L1, true);
    object.insert("error"_L1, QLatin1StringView(error));
    if (!limits.isEmpty())
        object.insert("quotaLimits"_L1, limits);
    return object;
}

QJsonObject limit(const char *type)
{
    return {{"status"_L1, "rejected"_L1},
            {"rateLimitType"_L1, QLatin1StringView(type)},
            {"resetsAt"_L1, kMorning.addSecs(3600).toSecsSinceEpoch()}};
}

} // namespace

void ClaudeSessionsTest::whyItStopped_data()
{
    QTest::addColumn<QByteArray>("error"); // as the hook has it
    QTest::addColumn<QJsonObject>("written");
    QTest::addColumn<QString>("reason");
    QTest::addColumn<QString>("limit");
    QTest::newRow("5 hours") << QByteArray("rate_limit")
                             << failed(3, "rate_limit", limit("five_hour")) << u"limit"_s
                             << u"five_hours"_s;
    QTest::newRow("a week") << QByteArray("rate_limit")
                            << failed(3, "rate_limit", limit("seven_day")) << u"limit"_s
                            << u"week"_s;
    QTest::newRow("a model's week")
        << QByteArray("rate_limit") << failed(3, "rate_limit", limit("seven_day_opus"))
        << u"limit"_s << u"model_week"_s;
    QTest::newRow("a limit with a new name")
        << QByteArray("rate_limit") << failed(3, "rate_limit", limit("monthly")) << u"limit"_s
        << QString();
    QTest::newRow("no limit of the plan")
        << QByteArray("rate_limit") << failed(3, "rate_limit") << u"too_many"_s << QString();
    QTest::newRow("only the line says it")
        << QByteArray() << failed(3, "server_error") << u"server"_s << QString();
    QTest::newRow("only the hook says it")
        << QByteArray("authentication_failed") << QJsonObject() << u"sign_in"_s << QString();
}

void ClaudeSessionsTest::whyItStopped()
{
    QFETCH(const QByteArray, error);
    QFETCH(const QJsonObject, written);
    watch();
    prompt(1);
    QTRY_COMPARE(sent(), u"turn.start"_s);
    if (!written.isEmpty())
        transcript(line(written) + others());
    take(4, "StopFailure", {{"error"_L1, QString::fromLatin1(error)}});
    QTRY_COMPARE(sent(), u"turn.start turn.error"_s);
    QCOMPARE(state(), u"error"_s);
    QVERIFY(last().failure);
    QTEST(last().failure->reason, "reason");
    QTEST(last().failure->limit, "limit");
    QCOMPARE(isSet(last().failure->until), last().failure->reason == u"limit");
    QVERIFY(!last().tokens); // no model wrote that line
    // The next turn begins without it.
    prompt(9);
    QTRY_COMPARE(state(), u"working"_s);
    QVERIFY(!last().failure);
}

// The error itself never waits for its reason for long.
void ClaudeSessionsTest::withoutALine()
{
    watch();
    prompt(1);
    QTRY_COMPARE(sent(), u"turn.start"_s);
    transcript(line(said("assistant", 2, text("I look at it."))));
    take(4, "StopFailure", {{"error"_L1, "something_new"_L1}});
    QTRY_COMPARE(sent(), u"turn.start turn.error"_s);
    QVERIFY(!last().failure);
}

// Its transcript begins with the other session's replies, which keep their IDs and times.
void ClaudeSessionsTest::aForkCountsItsOwnReplies()
{
    const auto reply = [](int second, const QString &id, int output) {
        QJsonObject object = said("assistant", second, text("Done."));
        QJsonObject message = object["message"_L1].toObject();
        message.insert("id"_L1, id);
        message.insert("model"_L1, "claude-x"_L1);
        message.insert("usage"_L1, QJsonObject{{"input_tokens"_L1, 1},
                                               {"cache_creation_input_tokens"_L1, 10},
                                               {"cache_read_input_tokens"_L1, 100},
                                               {"output_tokens"_L1, output}});
        object.insert("message"_L1, message);
        return line(object);
    };
    const auto run = [&](const char *source) {
        init();
        transcript(reply(1, u"msg_a"_s, 1000) + reply(2, u"msg_b"_s, 2000));
        take(10, "SessionStart", {{"source"_L1, QLatin1StringView(source)}});
        prompt(11);
        transcript(reply(12, u"msg_c"_s, 40));
        take(13, "Stop");
        if (!waitUntil([&] { return sent().endsWith("turn.end"_L1); }))
            qFatal("no turn.end");
        return last().tokens.value_or(Tokens());
    };
    const Tokens forked = run("fork");
    QCOMPARE(forked.output, 40);
    QCOMPARE(forked.cacheRead, 100);
    QCOMPARE(forked.context, 111);
    // One that is opened again has used what is in its transcript itself.
    QCOMPARE(run("resume").output, 3040);
}

// The desktop app gives it after the first prompt, which no hook says before the next one.
void ClaudeSessionsTest::theAppsTitle()
{
    const auto name = [this](const QByteArray &file) {
        m_fixture->write(u"t/custom-title.json"_s, file, QIODevice::WriteOnly);
    };
    prompt(1);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(session().title, u"Fix it"_s);
    name(R"({"customTitle":"Repair the shop","by":"host"})");
    take(2, "PostToolUse", {{"tool_name"_L1, "Read"_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(sent(), u"turn.start tool.end"_s);
    QCOMPARE(session().title, u"Repair the shop"_s);
    QVERIFY(!cached()->titleChanged);

    // A hook that has one is newer than the file, and is not said again.
    take(3, "UserPromptSubmit", {{"prompt"_L1, "Go on"_L1}, {"session_title"_L1, "The shop"_L1}});
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(session().title, u"The shop"_s);
    name(R"({"customTitle":"The shop"})");
    take(4, "Interrupt");
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(last().type, EventType::TurnEnd);
    QCOMPARE(last().titleSource, TitleSource::None);

    // A file that cannot be read changes nothing, and a key stays out of it.
    for (const QByteArray &file : {QByteArray("{"), QByteArray(R"({"customTitle":7})")}) {
        name(file);
        QCOMPARE(claudeTitle(m_fixture->at(u"t.jsonl"_s)), QString());
    }
    name(R"({"customTitle":"Shop TOKEN=abcd1234"})");
    QCOMPARE(claudeTitle(m_fixture->at(u"t.jsonl"_s)), u"Shop TOKEN=[secret]"_s);
    QCOMPARE(claudeTitle(m_fixture->at(u"other.jsonl"_s)), QString());
    QCOMPARE(claudeTitle({}), QString());
}

QTEST_GUILESS_MAIN(ClaudeSessionsTest)
#include "tst_claudesessions.moc"
