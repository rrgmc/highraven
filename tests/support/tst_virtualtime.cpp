#include "support/VirtualTime.h"
#include "support/Wait.h"

#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

// The time of the tests that move it themselves.
class VirtualTimeTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::install(); }

private slots:
    void cleanup() { m_time.passWhileWaiting(false); }

    void firesInOrderAndNotBefore()
    {
        QStringList fired;
        QTimer late;
        QTimer often;
        late.setSingleShot(true);
        connect(&late, &QTimer::timeout, this, [&] { fired.append("late"); });
        connect(&often, &QTimer::timeout, this, [&] { fired.append("often"); });
        late.start(1h + 1ms);
        often.start(30min);
        const SteadyClock::time_point start = SteadyClock::now();
        const WallClock::time_point wallStart = WallClock::now();
        m_time.advance(30min - 1ms);
        QCOMPARE(fired, QStringList());
        QCOMPARE(often.remainingTime(), 1);
        m_time.advance(1ms);
        QCOMPARE(fired, QStringList{"often"});
        m_time.advance(30min + 1ms);
        QCOMPARE(fired, (QStringList{"often", "often", "late"}));
        QVERIFY(!late.isActive());
        QVERIFY(SteadyClock::now() - start == 1h + 1ms);
        QVERIFY(WallClock::now() - wallStart == 1h + 1ms);
    }

    void takesATimerStartedOrStoppedByAnother()
    {
        int fired = 0;
        QTimer first;
        QTimer second;
        QTimer never;
        for (QTimer *timer : {&first, &second, &never})
            timer->setSingleShot(true);
        connect(&first, &QTimer::timeout, this, [&] {
            never.stop();
            second.start(5s);
        });
        connect(&second, &QTimer::timeout, this, [&] { ++fired; });
        connect(&never, &QTimer::timeout, this, [&] { fired += 100; });
        first.start(5s);
        never.start(5s);
        m_time.advance(10s - 1ms);
        QCOMPARE(fired, 0);
        m_time.advance(1ms);
        QCOMPARE(fired, 1);
    }

    // A timer of 0 ms is the next turn of the event loop, and needs no time.
    void needsNoTimeForATimerOfZero()
    {
        bool hasFired = false;
        QTimer::singleShot(0, this, [&] { hasFired = true; });
        QTRY_VERIFY(hasFired);
        QTimer again;
        connect(&again, &QTimer::timeout, this, [] {});
        again.start(0);
        m_time.advance(1s); // which ends
    }

    void standsStillInAWait()
    {
        bool hasFired = false;
        QTimer::singleShot(1ms, this, [&] { hasFired = true; });
        QThread::msleep(20);
        QTest::qWait(20);
        for (int i = 0; i < 5; ++i)
            handleNextEvents();
        QVERIFY(!hasFired);
        m_time.advance(1ms);
        QVERIFY(hasFired);
    }

    // As when the system runs something else for a long time.
    void countsAStallAsAMoment()
    {
        m_time.passWhileWaiting();
        const SteadyClock::time_point start = SteadyClock::now();
        bool hasStalled = false;
        QTimer::singleShot(0, this, [&] {
            QThread::msleep(200);
            hasStalled = true;
        });
        handleNextEvents();
        QVERIFY(hasStalled);
        QVERIFY(SteadyClock::now() - start <= 10ms);
    }

    // Else a test that keeps the event loop busy would stop its own time.
    void passesWhileMuchHappens()
    {
        m_time.passWhileWaiting();
        QTimer busy;
        connect(&busy, &QTimer::timeout, this, [] {});
        busy.start(0);
        bool hasFired = false;
        QTimer::singleShot(50ms, this, [&] { hasFired = true; });
        const SteadyClock::time_point start = SteadyClock::now();
        QTRY_VERIFY(hasFired);
        QVERIFY(SteadyClock::now() - start >= 50ms);
    }

    void passesToSeeThatNothingHappens()
    {
        bool hasFired = false;
        QTimer::singleShot(100ms, this, [&] { hasFired = true; });
        QVERIFY(staysFalse([&] { return hasFired; }, 90ms));
        QVERIFY(!staysFalse([&] { return hasFired; }, 1h));
    }

    void leavesSocketsAlone()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, server.serverPort());
        QTRY_VERIFY(server.hasPendingConnections());
        const std::unique_ptr<QTcpSocket> other(server.nextPendingConnection());
        other->write("hello");
        QTRY_COMPARE(client.bytesAvailable(), 5);
    }

private:
    VirtualTime &m_time = VirtualTime::get();
};

QTEST_GUILESS_MAIN(VirtualTimeTest)
#include "tst_virtualtime.moc"
