#include "paired/CollectorRanking.h"

#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

Fingerprint made(const QByteArray &of)
{
    return Fingerprint::ofPublicKey(of);
}

const Fingerprint kHome = made("home");
const Fingerprint kOffice = made("office");
const Fingerprint kLaptop = made("laptop");

} // namespace

class CollectorRankingTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void hasNoneWithoutAny();
    void startsWithTheBestAndNotTheFastest();
    void doesNotWaitForeverForTheBest();
    void speaksOfThePreferredOneWhileNoneAnswers();
    void movesDownAtOnce();
    void movesUpAfterASteadyMinute();
    void startsTheMinuteAgainAfterASilence();
    void neverMovesBetweenTwoThatDoNotAnswer();
    void stayWithTheOneChosenByHand();
    void followsANewOrderAtOnce();
    void forgetsOneThatIsGone();
    void saysWhenToLookAgain();

private:
    using Time = CollectorRanking::Time;

    const Time m_start{1h};
    CollectorRanking m_ranking;
};

void CollectorRankingTest::init()
{
    m_ranking = CollectorRanking();
    m_ranking.setOrder({kHome, kOffice, kLaptop}, m_start);
}

void CollectorRankingTest::hasNoneWithoutAny()
{
    CollectorRanking empty;
    empty.setOrder({}, m_start);
    QVERIFY(empty.current(m_start + 1h).isNull());
    QVERIFY(!empty.nextLook());
}

void CollectorRankingTest::startsWithTheBestAndNotTheFastest()
{
    m_ranking.noteAnswer(kLaptop, m_start + 10ms);
    QVERIFY(m_ranking.current(m_start + 10ms).isNull());
    m_ranking.noteSilence(kOffice, m_start + 50ms);
    QVERIFY(m_ranking.current(m_start + 50ms).isNull());
    m_ranking.noteAnswer(kHome, m_start + 200ms);
    QCOMPARE(m_ranking.current(m_start + 200ms), kHome);
}

void CollectorRankingTest::doesNotWaitForeverForTheBest()
{
    m_ranking.noteAnswer(kLaptop, m_start + 10ms);
    QVERIFY(m_ranking.current(m_start + 2999ms).isNull());
    QCOMPARE(m_ranking.current(m_start + 3s), kLaptop);
    // And then the others need their minute.
    m_ranking.noteAnswer(kHome, m_start + 4s);
    QCOMPARE(m_ranking.current(m_start + 4s), kLaptop);
    QCOMPARE(m_ranking.current(m_start + 64s), kHome);

    // With the better ones known to be silent there is nothing to wait for.
    init();
    m_ranking.noteAnswer(kLaptop, m_start + 10ms);
    m_ranking.noteSilence(kHome, m_start + 20ms);
    m_ranking.noteSilence(kOffice, m_start + 20ms);
    QCOMPARE(m_ranking.current(m_start + 20ms), kLaptop);
}

void CollectorRankingTest::speaksOfThePreferredOneWhileNoneAnswers()
{
    for (const Fingerprint &id : {kHome, kOffice, kLaptop})
        m_ranking.noteSilence(id, m_start + 1s);
    QCOMPARE(m_ranking.current(m_start + 1s), kHome);
    QVERIFY(!m_ranking.isAnswering(kHome));
    // The first that comes is taken, without a minute.
    m_ranking.noteAnswer(kLaptop, m_start + 10min);
    QCOMPARE(m_ranking.current(m_start + 10min), kLaptop);
}

void CollectorRankingTest::movesDownAtOnce()
{
    for (const Fingerprint &id : {kHome, kOffice, kLaptop})
        m_ranking.noteAnswer(id, m_start);
    QCOMPARE(m_ranking.current(m_start), kHome);
    m_ranking.noteSilence(kHome, m_start + 5s);
    QCOMPARE(m_ranking.current(m_start + 5s), kOffice);
    m_ranking.noteSilence(kOffice, m_start + 6s);
    QCOMPARE(m_ranking.current(m_start + 6s), kLaptop);
}

void CollectorRankingTest::movesUpAfterASteadyMinute()
{
    movesDownAtOnce();
    const Time back = m_start + 10min;
    m_ranking.noteAnswer(kOffice, back);
    m_ranking.noteAnswer(kHome, back + 30s);
    QCOMPARE(m_ranking.current(back + 59s), kLaptop);
    QCOMPARE(m_ranking.current(back + 60s), kOffice);
    m_ranking.noteAnswer(kHome, back + 70s); // again and again: it goes on since the first
    QCOMPARE(m_ranking.current(back + 89s), kOffice);
    QCOMPARE(m_ranking.current(back + 90s), kHome);
}

void CollectorRankingTest::startsTheMinuteAgainAfterASilence()
{
    movesDownAtOnce();
    const Time back = m_start + 10min;
    for (int i = 0; i < 5; ++i) { // comes and goes
        m_ranking.noteAnswer(kHome, back + i * 50s);
        QCOMPARE(m_ranking.current(back + i * 50s + 40s), kLaptop);
        m_ranking.noteSilence(kHome, back + i * 50s + 45s);
    }
    m_ranking.noteAnswer(kHome, back + 10min);
    QCOMPARE(m_ranking.current(back + 10min + 59s), kLaptop);
    QCOMPARE(m_ranking.current(back + 11min), kHome);
}

void CollectorRankingTest::neverMovesBetweenTwoThatDoNotAnswer()
{
    movesDownAtOnce();
    m_ranking.noteSilence(kLaptop, m_start + 7s);
    QCOMPARE(m_ranking.current(m_start + 1h), kLaptop);
}

void CollectorRankingTest::stayWithTheOneChosenByHand()
{
    for (const Fingerprint &id : {kHome, kOffice, kLaptop})
        m_ranking.noteAnswer(id, m_start);
    QCOMPARE(m_ranking.current(m_start), kHome);
    m_ranking.choose(kLaptop);
    QVERIFY(!m_ranking.isAutomatic());
    QCOMPARE(m_ranking.current(m_start + 1s), kLaptop);
    m_ranking.noteSilence(kLaptop, m_start + 2s);
    QCOMPARE(m_ranking.current(m_start + 1h), kLaptop);
    QVERIFY(!m_ranking.nextLook());
    m_ranking.chooseAutomatically(m_start + 1h);
    QVERIFY(m_ranking.isAutomatic());
    QCOMPARE(m_ranking.current(m_start + 1h), kHome); // at once: the user asked
    m_ranking.choose(made("another"));
    QVERIFY(m_ranking.isAutomatic());
}

void CollectorRankingTest::followsANewOrderAtOnce()
{
    for (const Fingerprint &id : {kHome, kOffice, kLaptop})
        m_ranking.noteAnswer(id, m_start);
    QCOMPARE(m_ranking.current(m_start), kHome);
    m_ranking.setOrder({kOffice, kHome, kLaptop}, m_start + 1s);
    QCOMPARE(m_ranking.current(m_start + 1s), kOffice);
    // One that is new and preferred is waited for, while the old one goes on.
    const Fingerprint newer = made("new");
    m_ranking.setOrder({newer, kOffice, kHome, kLaptop}, m_start + 2s);
    QCOMPARE(m_ranking.current(m_start + 2s), kOffice);
    m_ranking.noteAnswer(newer, m_start + 2500ms);
    QCOMPARE(m_ranking.current(m_start + 2500ms), newer);
}

void CollectorRankingTest::forgetsOneThatIsGone()
{
    for (const Fingerprint &id : {kHome, kOffice, kLaptop})
        m_ranking.noteAnswer(id, m_start);
    m_ranking.choose(kHome);
    QCOMPARE(m_ranking.current(m_start), kHome);
    m_ranking.setOrder({kOffice, kLaptop}, m_start + 1s);
    QVERIFY(m_ranking.isAutomatic());
    QCOMPARE(m_ranking.current(m_start + 1s), kOffice);
    m_ranking.setOrder({}, m_start + 2s);
    QVERIFY(m_ranking.current(m_start + 2s).isNull());
}

void CollectorRankingTest::saysWhenToLookAgain()
{
    QCOMPARE(m_ranking.nextLook(), m_start + CollectorRanking::kFirstWait);
    movesDownAtOnce();
    QVERIFY(!m_ranking.nextLook());
    m_ranking.noteAnswer(kOffice, m_start + 20s);
    m_ranking.noteAnswer(kHome, m_start + 10s);
    QCOMPARE(m_ranking.nextLook(), m_start + 70s);
}

QTEST_GUILESS_MAIN(CollectorRankingTest)
#include "tst_collectorranking.moc"
