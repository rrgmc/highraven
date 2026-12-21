// Sessions whose process ends without a word, through Reporter's queues to what the collector makes
// of them. The processes are invented.
#include "QueueFixture.h"
#include "collector/SessionTimeline.h"
#include "platform/core/ProcessWatch.h"
#include "reporter/Liveness.h"
#include "reporter/SessionQueues.h"
#include "support/Wait.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// Ends processes when a test says so, and those in `gone` as soon as they are watched.
class FakeProcessWatch : public ProcessWatch
{
public:
    explicit FakeProcessWatch(const QSet<qint64> &gone) : m_gone(gone) {}

    void watch(const ProcessIdentity &process) override
    {
        watched.insert(process);
        if (m_gone.contains(process.id)) {
            QMetaObject::invokeMethod(
                this, [this, process] { end(process, {}); }, Qt::QueuedConnection);
        }
    }
    void forget(const ProcessIdentity &process) override { watched.remove(process); }
    void end(const ProcessIdentity &process, const QDateTime &at)
    {
        if (watched.remove(process))
            emit ended(process, at);
    }

    QSet<ProcessIdentity> watched;

private:
    const QSet<qint64> &m_gone;
};

ProcessIdentity process(qint64 id)
{
    return {id, u"t%1"_s.arg(id), processPlace()};
}

// An event, `second`s after kMorning, from a hook below these processes.
HandOver below(QList<HandOver::Process> above, int second, const QString &name,
               const QJsonObject &input, const QString &session)
{
    HandOver event =
        hook(int(above.first().id) * 1000 + second, name, input, session, kMorning.addSecs(second));
    event.processes = std::move(above);
    event.processPlace = processPlace();
    return event;
}

// From a session of Claude Code that the process with this ID runs.
HandOver from(qint64 id, int second, const QString &name, const QJsonObject &input = {},
              const QString &session = u"s1"_s)
{
    return below({{id, process(id).started, u"/opt/claude"_s}}, second, name, input, session);
}

} // namespace

class LivenessTest : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void endsItsSession();
    void allSessionsOfOneProcess();
    void aWordOfItsOwnIsEnough();
    void itsOwnWordComesLate();
    void whatCameBeforeGoesFirst();
    void aHookThatOutlivesIt();
    void aLateHookOfAnEndedSession();
    void resumedElsewhere();
    void resumedAfterTheEnd();
    void aHookThatLostItsParent();
    void noProcessToWatch();
    void goneWhileReporterWasAway();
    void resumedWhileReporterWasAway();
    void stillThereAfterARestart();
    void anEndThatCannotBeQueued();
    void theSameEndTwice();
    void keepsTheLocalLink();

private:
    // As at a start of Reporter, with what the cache has on disk.
    void start();
    void take(const HandOver &event) { m_queues->take(event); }
    void end(qint64 id, int second) { m_watch->end(process(id), kMorning.addSecs(second)); }
    QString types(const QString &session = u"s1"_s) const { return m_fixture->sink.types(session); }
    // What the collector makes of s1, which puts the events in the order in which they happened.
    Session session() const
    {
        QList<Event> events = m_fixture->sink.events;
        events.removeIf([](const Event &event) { return event.sessionId != "s1"_L1; });
        std::sort(events.begin(), events.end(), happenedBefore);
        SessionTimeline timeline;
        for (const Event &event : std::as_const(events))
            timeline.apply(event, {});
        return timeline.session();
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<SessionCache> m_cache;
    std::unique_ptr<SessionQueues> m_queues;
    std::unique_ptr<Liveness> m_liveness;
    FakeProcessWatch *m_watch = nullptr;
    QList<HandOver> m_spool; // given when Liveness asks for what is there
    QSet<qint64> m_gone;
    Liveness::Options m_options;
};

void LivenessTest::init()
{
    m_liveness.reset();
    m_queues.reset();
    m_cache.reset();
    m_fixture = std::make_unique<QueueFixture>();
    m_spool.clear();
    m_gone.clear();
    m_options.settle = 1ms;
    m_options.again = 60s;
    start();
}

void LivenessTest::start()
{
    m_liveness.reset();
    m_queues.reset();
    m_cache = std::make_unique<SessionCache>(m_fixture->paths);
    QVERIFY(m_cache->load(QDateTime::currentDateTimeUtc(), nullptr));
    SessionQueues::Options options;
    options.hold = 1ms;
    options.askForRemote = [](const QString &) { return std::optional(QString()); };
    m_queues =
        std::make_unique<SessionQueues>(m_fixture->paths, m_fixture->config, *m_cache,
                                        m_fixture->sink, nullptr, &m_fixture->accounts, options);
    auto watch = std::make_unique<FakeProcessWatch>(m_gone);
    m_watch = watch.get();
    m_liveness = std::make_unique<Liveness>(
        *m_cache, *m_queues, std::move(watch),
        [this](const std::function<void()> &then) {
            const QList<HandOver> spool = std::exchange(m_spool, {});
            for (const HandOver &event : spool)
                take(event);
            QMetaObject::invokeMethod(m_queues.get(), then, Qt::QueuedConnection);
        },
        m_options);
    m_liveness->start();
}

void LivenessTest::endsItsSession()
{
    take(from(10, 1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(m_watch->watched, QSet{process(10)});
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    const Event &last = m_fixture->sink.events.last();
    QCOMPARE(last.reason, u"process_exit"_s);
    QCOMPARE(last.origin, EventOrigin::Liveness);
    QCOMPARE(last.confidence, Confidence::NotSaid); // neither its word nor a guess
    QVERIFY(last.nativeEvent.isEmpty());
    QCOMPARE(last.machine, u"laptop"_s);
    QCOMPARE(last.accountPlace, u"~/.claude"_s);
    QVERIFY(!last.accountId.isEmpty());
    QCOMPARE(timeToText(last.time), u"2026-12-18T09:01:00.000Z"_s);
    QVERIFY(!isSet(last.lastSeenAt)); // it is known when
    QVERIFY(Event::fromJson(last.toJson()));
    QCOMPARE(session().state, SessionState::Ended);
    QCOMPARE(session().title, u"Fix it"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(m_cache->keys().isEmpty());
    QVERIFY(m_watch->watched.isEmpty());
}

void LivenessTest::allSessionsOfOneProcess()
{
    for (int i = 0; i < 100; ++i)
        take(from(10, i + 1, u"UserPromptSubmit"_s, {}, u"s%1"_s.arg(i)));
    take(from(11, 200, u"UserPromptSubmit"_s, {}, u"other"_s));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(m_watch->watched.size(), 2);
    end(10, 300);
    QTRY_COMPARE(m_fixture->sink.events.size(), 201);
    QCOMPARE(types(u"s0"_s), u"turn.start session.end"_s);
    QCOMPARE(types(u"s99"_s), u"turn.start session.end"_s);
    QCOMPARE(types(u"other"_s), u"turn.start"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(m_watch->watched, QSet{process(11)});
}

// Its hook is still on its way when the process is gone.
void LivenessTest::aWordOfItsOwnIsEnough()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    take(from(11, 1, u"UserPromptSubmit"_s, {}, u"s2"_s));
    QTRY_VERIFY(m_queues->isIdle());
    m_spool = {from(10, 59, u"SessionEnd"_s, {{"reason"_L1, "other"_L1}})};
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    end(11, 60);
    QTRY_COMPARE(types(u"s2"_s), u"turn.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(types(), u"turn.start session.end"_s);
    QCOMPARE(session().stateEvent, u"SessionEnd"_s);
}

void LivenessTest::itsOwnWordComesLate()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(m_queues->isIdle());
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    take(from(10, 59, u"SessionEnd"_s, {{"reason"_L1, "other"_L1}}));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(types(), u"turn.start session.end"_s);

    // It counts when another process has had the session since.
    take(from(11, 70, u"SessionEnd"_s));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(types(), u"turn.start session.end session.end"_s);
}

void LivenessTest::whatCameBeforeGoesFirst()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(m_queues->isIdle());
    m_spool = {from(10, 2, u"PostToolUse"_s, {{"tool_name"_L1, "Bash"_L1}}),
               from(10, 3, u"Stop"_s, {{"last_assistant_message"_L1, "Done."_L1}})};
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start turn.end session.end"_s); // one heartbeat is enough
    QCOMPARE(session().state, SessionState::Ended);
}

// Started in the last moment, it notes its time when the agent is gone already.
void LivenessTest::aHookThatOutlivesIt()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(m_queues->isIdle());
    m_spool = {from(10, 61, u"Stop"_s)};
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start turn.end session.end"_s);
    QCOMPARE(session().state, SessionState::Ended);
    QTRY_VERIFY(m_queues->isIdle());

    // Even after the end went out.
    m_gone.insert(10);
    take(from(10, 62, u"UserPromptSubmit"_s));
    QTRY_COMPARE(types(), u"turn.start turn.end session.end turn.start session.end"_s);
    QCOMPARE(session().state, SessionState::Ended);
    QVERIFY(m_fixture->sink.events[2].id != m_fixture->sink.events[4].id);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(m_cache->keys().isEmpty());
}

// The process goes on with another session, as after /clear. Its end is not a second one of the
// first session.
void LivenessTest::aLateHookOfAnEndedSession()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    take(from(10, 10, u"SessionEnd"_s, {{"reason"_L1, "clear"_L1}}));
    take(from(10, 9, u"Stop"_s));
    take(from(10, 11, u"SessionStart"_s, {{"source"_L1, "clear"_L1}}, u"s2"_s));
    QTRY_VERIFY(m_queues->isIdle());
    end(10, 60);
    QTRY_COMPARE(types(u"s2"_s), u"session.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(types(), u"turn.start session.end turn.end"_s);
    QCOMPARE(session().state, SessionState::Ended);
}

void LivenessTest::resumedElsewhere()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    take(from(11, 5, u"SessionStart"_s, {{"source"_L1, "resume"_L1}}));
    take(from(10, 4, u"Stop"_s)); // late, so it says nothing new
    take(from(10, 1, u"UserPromptSubmit"_s, {}, u"s2"_s));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(m_watch->watched, (QSet{process(10), process(11)}));
    end(10, 60);
    QTRY_COMPARE(types(u"s2"_s), u"turn.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(!types().contains("session.end"_L1));

    // What shows it can still be on its way when the old one ends.
    take(from(11, 61, u"UserPromptSubmit"_s, {}, u"s3"_s));
    QTRY_VERIFY(m_queues->isIdle());
    m_spool = {from(12, 65, u"SessionStart"_s, {{"source"_L1, "resume"_L1}})};
    end(11, 70);
    QTRY_COMPARE(types(u"s3"_s), u"turn.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(!types().contains("session.end"_L1));
    end(12, 80);
    QTRY_VERIFY(types().endsWith("session.end"_L1));
}

void LivenessTest::resumedAfterTheEnd()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(m_queues->isIdle());
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    take(from(11, 70, u"SessionStart"_s, {{"source"_L1, "resume"_L1}}));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(session().state, SessionState::Idle);
    QCOMPARE(m_watch->watched, QSet{process(11)});
    end(11, 80);
    QTRY_COMPARE(types(), u"turn.start session.end session.start session.end"_s);
}

// Killed while one of its hooks starts: what was known of the session still counts.
void LivenessTest::aHookThatLostItsParent()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    take(hook(2, u"Stop"_s, {}, u"s1"_s, kMorning.addSecs(2)));
    QTRY_VERIFY(m_queues->isIdle());
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start turn.end session.end"_s);
}

// A session of Codex that goes on in a terminal, in the process that all of them share.
void LivenessTest::noProcessToWatch()
{
    const auto codex = [](qint64 id, const QString &parent, int second) {
        HandOver event = below({{5, u"t5"_s, u"/bin/sh"_s},
                                {id, process(id).started, u"/opt/codex"_s},
                                {6, u"t6"_s, parent}},
                               second, u"UserPromptSubmit"_s, {}, u"s1"_s);
        event.agent = u"codex"_s;
        return event;
    };
    take(codex(10, u"/opt/ChatGPT"_s, 1));
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(m_watch->watched, QSet{process(10)});
    take(codex(11, u"/opt/codex"_s, 2));
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(m_watch->watched.isEmpty());
}

void LivenessTest::goneWhileReporterWasAway()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    take(from(10, 5, u"SessionStart"_s, {}, u"only opened"_s));
    QTRY_VERIFY(m_queues->isIdle());
    m_gone.insert(10);
    m_spool = {from(10, 7, u"Stop"_s)}; // while nobody listened
    const QDateTime before = QDateTime::currentDateTimeUtc();
    start();
    QTRY_COMPARE(types(), u"turn.start turn.end session.end"_s);
    QTRY_COMPARE(types(u"only opened"_s), u"session.start session.end"_s);
    for (const Event &event : std::as_const(m_fixture->sink.events)) {
        if (event.type != EventType::SessionEnd)
            continue;
        // When it was noticed, and since when nothing was heard.
        QVERIFY(event.time >= Time(std::chrono::milliseconds(before.toMSecsSinceEpoch())));
        QCOMPARE(timeToText(event.lastSeenAt), event.sessionId == "s1"_L1
                                                   ? u"2026-12-18T09:00:07.000Z"_s
                                                   : u"2026-12-18T09:00:05.000Z"_s);
    }
}

void LivenessTest::resumedWhileReporterWasAway()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    take(from(10, 1, u"UserPromptSubmit"_s, {}, u"s2"_s));
    QTRY_VERIFY(m_queues->isIdle());
    m_gone.insert(10);
    m_spool = {from(11, 7, u"SessionStart"_s, {{"source"_L1, "resume"_L1}})};
    start();
    QTRY_COMPARE(types(u"s2"_s), u"turn.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QCOMPARE(types(), u"turn.start session.start"_s);
    QCOMPARE(m_watch->watched, QSet{process(11)});
}

void LivenessTest::stillThereAfterARestart()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(m_queues->isIdle());
    start();
    QCOMPARE(m_watch->watched, QSet{process(10)});
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    QVERIFY(!isSet(m_fixture->sink.events.last().lastSeenAt));
}

void LivenessTest::anEndThatCannotBeQueued()
{
    m_options.again = 10ms;
    start();
    take(from(10, 1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(m_queues->isIdle());
    m_fixture->sink.isFull = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"could not be queued"_s));
    end(10, 60);
    QTRY_VERIFY(m_fixture->sink.refused > 1); // tried again
    QCOMPARE(m_cache->keys().size(), 1);      // else nobody would know of it any more
    m_fixture->sink.isFull = false;
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(m_cache->keys().isEmpty());
}

// Reporter is killed right after the event is safe, and before the cache forgets the session.
void LivenessTest::theSameEndTwice()
{
    take(from(10, 1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(m_queues->isIdle());
    const QString sessions = m_fixture->paths.dataFolder(App::Reporter) + u"/sessions/"_s;
    const QStringList files = QDir(sessions).entryList(QDir::Files);
    QCOMPARE(files.size(), 1);
    QVERIFY(QFile::copy(sessions + files[0], m_fixture->at(u"kept"_s)));
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    QTRY_VERIFY(m_queues->isIdle());
    QVERIFY(QFile::copy(m_fixture->at(u"kept"_s), sessions + files[0]));
    m_gone.insert(10);
    start();
    QTRY_COMPARE(types(), u"turn.start session.end session.end"_s);
    QCOMPARE(m_fixture->sink.events[1].id, m_fixture->sink.events[2].id); // so it counts once
}

// The agent's app still has a session that ended, and nothing connects to it.
void LivenessTest::keepsTheLocalLink()
{
    HandOver event = from(10, 1, u"UserPromptSubmit"_s);
    event.appSession = u"local_1a"_s;
    event.remoteSession = u"session_01AB"_s;
    take(event);
    QTRY_VERIFY(m_queues->isIdle());
    start();
    end(10, 60);
    QTRY_COMPARE(types(), u"turn.start session.end"_s);
    QCOMPARE(m_fixture->sink.events.last().open,
             (OpenLinks{{}, {}, u"claude://claude.ai/epitaxy/local_1a"_s}));
}

QTEST_GUILESS_MAIN(LivenessTest)
#include "tst_liveness.moc"
