#include "reporter/FollowedCollector.h"

#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;

class FollowedCollectorTest : public QObject
{
    Q_OBJECT

private slots:
    void takesTheBest();
    void givesTheBestAMoment();
    void movesDownAtOnce();
    void movesUpWhenSteady();
    void isNotMovedByOneThatComesAndGoes();
    void waitsAgainWhenAllWereGone();
    void hasNone();

private:
    const FollowedCollector::Time m_start{1000s};
};

void FollowedCollectorTest::takesTheBest()
{
    FollowedCollector followed(2, m_start);
    QCOMPARE(followed.update(m_start), -1);
    QVERIFY(followed.isSettled());
    followed.reached(0, m_start);
    QVERIFY(!followed.isSettled());
    QCOMPARE(followed.update(m_start), 0);
    QVERIFY(followed.isSettled());
    followed.reached(1, m_start);
    QCOMPARE(followed.update(m_start + 1h), 0);
}

void FollowedCollectorTest::givesTheBestAMoment()
{
    FollowedCollector followed(2, m_start);
    followed.reached(1, m_start);
    QCOMPARE(followed.update(m_start + 4s), -1);
    QVERIFY(!followed.isSettled());
    FollowedCollector other = followed;
    other.reached(0, m_start + 4s);
    QCOMPARE(other.update(m_start + 4s), 0);
    QCOMPARE(followed.update(m_start + 5s), 1);
}

void FollowedCollectorTest::movesDownAtOnce()
{
    FollowedCollector followed(3, m_start);
    for (const int i : {0, 1, 2})
        followed.reached(i, m_start);
    QCOMPARE(followed.update(m_start), 0);
    followed.lost(0, m_start + 1h);
    QCOMPARE(followed.update(m_start + 1h), 1);
    followed.lost(1, m_start + 2h);
    QCOMPARE(followed.update(m_start + 2h), 2);
}

void FollowedCollectorTest::movesUpWhenSteady()
{
    FollowedCollector followed(2, m_start);
    followed.reached(1, m_start);
    QCOMPARE(followed.update(m_start + 5s), 1);
    followed.reached(0, m_start + 10s);
    QCOMPARE(followed.update(m_start + 69s), 1);
    QVERIFY(!followed.isSettled());
    QCOMPARE(followed.update(m_start + 70s), 0);
}

void FollowedCollectorTest::isNotMovedByOneThatComesAndGoes()
{
    FollowedCollector followed(2, m_start);
    followed.reached(1, m_start);
    QCOMPARE(followed.update(m_start + 5s), 1);
    for (auto at = m_start + 10s; at < m_start + 10min; at += 50s) {
        followed.reached(0, at);
        QCOMPARE(followed.update(at + 49s), 1);
        followed.lost(0, at + 49s);
        QVERIFY(followed.isSettled());
    }
}

void FollowedCollectorTest::waitsAgainWhenAllWereGone()
{
    FollowedCollector followed(2, m_start);
    followed.reached(0, m_start);
    QCOMPARE(followed.update(m_start), 0);
    followed.lost(0, m_start + 1h);
    QCOMPARE(followed.update(m_start + 1h), -1);
    // As after a lost network: the lesser one answers a moment before the better one.
    followed.reached(1, m_start + 1h + 1s);
    QCOMPARE(followed.update(m_start + 1h + 1s), -1);
    followed.reached(0, m_start + 1h + 2s);
    QCOMPARE(followed.update(m_start + 1h + 2s), 0);
}

void FollowedCollectorTest::hasNone()
{
    FollowedCollector followed(0, m_start);
    QCOMPARE(followed.update(m_start + 1h), -1);
    QVERIFY(followed.isSettled());
}

QTEST_GUILESS_MAIN(FollowedCollectorTest)
#include "tst_followedcollector.moc"
