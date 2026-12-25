// Which session the key for the next one goes to.
#include "InMemoryPanels.h"
#include "ui/sessions/NextSession.h"

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class NextSessionTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        live = std::make_unique<InMemoryPanels>();
        QVERIFY(live->connect());
    }
    void cleanup() { live.reset(); }

    void theLongestWaitFirst()
    {
        NextSession next(live->data());
        QCOMPARE(next.take(), QString());
        put("b", SessionState::NeedsInput, 5min);
        put("a", SessionState::Error, 9min);
        put("works", SessionState::Working, 20min);
        put("idle", SessionState::Finished, 20min);
        Session silent = made("silent", SessionState::Working, 30min);
        silent.stuck = true;
        silent.lastEventAt = live->now() - 7min;
        put(silent);
        QCOMPARE(next.take(), QStringLiteral("a"));
        QCOMPARE(next.take(), QStringLiteral("silent"));
        QCOMPARE(next.take(), QStringLiteral("b"));
        QCOMPARE(next.take(), QStringLiteral("a")); // and round again
    }

    void whatChangesMeanwhile()
    {
        NextSession next(live->data());
        put("a", SessionState::NeedsInput, 9min);
        put("b", SessionState::NeedsInput, 5min);
        QCOMPARE(next.take(), QStringLiteral("a"));
        // It was answered, and asks again: that is another wait.
        put("a", SessionState::NeedsInput, 1min);
        QCOMPARE(next.take(), QStringLiteral("b"));
        QCOMPARE(next.take(), QStringLiteral("a"));
        put("a", SessionState::Working, 0min);
        QCOMPARE(next.take(), QStringLiteral("b"));
        put("b", SessionState::Working, 0min);
        QCOMPARE(next.take(), QString());
    }

    void whatIsLeftOut()
    {
        NextSession next(live->data());
        Session old = made("old", SessionState::NeedsInput, 100h);
        old.stale = true;
        put(old);
        Session away = made("away", SessionState::NeedsInput, 9min);
        away.archived = true;
        put(away);
        QCOMPARE(next.take(), QString());
    }

    void skipsWhatIsSetAside()
    {
        NextSession next(live->data());
        for (const SessionState state : {SessionState::NeedsInput, SessionState::Working}) {
            Session aside = made(toText(state), state, 60min);
            aside.stuck = state == SessionState::Working;
            aside.status.kind = SessionStatus::Kind::SetAside;
            live->data().put(aside);
        }
        QCOMPARE(next.take(), QString());
    }

    void skipsWhatItsLevelLeavesOut()
    {
        NextSession next(live->data());
        Session quiet = made("quiet", SessionState::NeedsInput, 60min);
        quiet.attention = SessionAttention{.level = "any", .since = live->now()};
        put(quiet);
        put("asks", SessionState::NeedsInput, 5min);
        QCOMPARE(next.take(), QStringLiteral("asks"));
        QCOMPARE(next.take(), QStringLiteral("asks"));
        quiet.attention->counts = true;
        put(quiet);
        QCOMPARE(next.take(), QStringLiteral("quiet"));
    }

    // Nothing can be done there until the limit is over.
    void aLimitComesLast()
    {
        NextSession next(live->data());
        Session limited = made("limited", SessionState::Error, 60min);
        limited.failure = Failure{.reason = "limit", .limit = {}, .until = live->now() + 1h};
        put(limited);
        put("asks", SessionState::NeedsInput, 5min);
        QCOMPARE(next.take(), QStringLiteral("asks"));
        QCOMPARE(next.take(), QStringLiteral("limited"));
        limited.failure->until = live->now() - 1min;
        put(limited);
        QCOMPARE(next.take(), QStringLiteral("limited"));
    }

private:
    Session made(const QString &id, SessionState state, std::chrono::minutes since) const
    {
        Session session;
        session.id = id;
        session.agent = "claude";
        session.state = state;
        session.stateSince = live->now() - since;
        session.lastEventAt = session.stateSince;
        return session;
    }
    void put(Session session)
    {
        session.status = statusOf(session);
        live->data().put(session);
    }
    void put(const QString &id, SessionState state, std::chrono::minutes since)
    {
        put(made(id, state, since));
    }

    std::unique_ptr<InMemoryPanels> live;
};

QTEST_MAIN(NextSessionTest)
#include "tst_nextsession.moc"
