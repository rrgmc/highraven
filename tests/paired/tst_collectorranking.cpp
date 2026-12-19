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

const Fingerprint kHome = made("home"); // the main one
const Fingerprint kOffice = made("office");
const Fingerprint kLaptop = made("laptop");

} // namespace

class CollectorRankingTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void hasNoneWithoutAny();
    void staysWithTheMainOne();
    void offersAnotherOneAfterAWhile();
    void offersNothingWithoutNeed();
    void usesTheStandInOnceTheUserSaysSo();
    void offersAThirdOne();
    void goesBackAfterASteadyMinute();
    void startsTheMinuteAgainAfterASilence();
    void takesTheMainOneFirstAfterARestart();
    void endsTheYesOnceTheMainOneIsBack();
    void goesBackAtOnceWhenAsked();
    void staysWithTheOneChosenByHand();
    void followsANewMainOneAtOnce();
    void forgetsOneThatIsGone();
    void beginsAgainAfterAPause();

private:
    using Time = CollectorRanking::Time;

    void allAnswer()
    {
        for (const Fingerprint &id : {kHome, kOffice, kLaptop})
            m_ranking.noteAnswer(id, m_start);
    }
    // The main one went at m_start + 5s, and the laptop stands in for it.
    void useTheLaptop()
    {
        allAnswer();
        QCOMPARE(m_ranking.current(m_start), kHome);
        m_ranking.noteSilence(kHome, m_start + 5s);
        m_ranking.setStandIn(kLaptop, m_start + 20s);
        QCOMPARE(m_ranking.current(m_start + 20s), kLaptop);
    }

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
    QVERIFY(!empty.offered(m_start + 1h));
    QVERIFY(!empty.nextLook(m_start));
}

void CollectorRankingTest::staysWithTheMainOne()
{
    m_ranking.noteAnswer(kLaptop, m_start + 10ms);
    QCOMPARE(m_ranking.current(m_start + 10ms), kHome);
    QCOMPARE(m_ranking.current(m_start + 1h), kHome);
    QVERIFY(!m_ranking.isAnswering(kHome));
    m_ranking.noteAnswer(kHome, m_start + 1h);
    QCOMPARE(m_ranking.current(m_start + 1h), kHome);
    m_ranking.noteSilence(kHome, m_start + 2h);
    QCOMPARE(m_ranking.current(m_start + 3h), kHome);
}

void CollectorRankingTest::offersAnotherOneAfterAWhile()
{
    allAnswer();
    QCOMPARE(m_ranking.current(m_start), kHome);
    const Time gone = m_start + 5min;
    m_ranking.noteSilence(kHome, gone);
    QVERIFY(!m_ranking.offered(gone));
    QCOMPARE(m_ranking.nextLook(gone), gone + CollectorRanking::kOfferAfter);
    QVERIFY(!m_ranking.offered(gone + 9999ms));
    QCOMPARE(m_ranking.offered(gone + 10s), kOffice); // the best of those that answer
    QVERIFY(!m_ranking.nextLook(gone + 10s));
    QCOMPARE(m_ranking.current(gone + 10s), kHome); // only offered
    m_ranking.noteSilence(kOffice, gone + 11s);
    QCOMPARE(m_ranking.offered(gone + 11s), kLaptop);
    m_ranking.noteSilence(kLaptop, gone + 12s);
    QVERIFY(!m_ranking.offered(gone + 12s));
    m_ranking.noteAnswer(kLaptop, gone + 1h);
    QCOMPARE(m_ranking.offered(gone + 1h), kLaptop);
    m_ranking.noteAnswer(kHome, gone + 2h);
    QVERIFY(!m_ranking.offered(gone + 2h));
}

void CollectorRankingTest::offersNothingWithoutNeed()
{
    // It is not known yet whether the main one answers.
    m_ranking.noteAnswer(kOffice, m_start);
    QVERIFY(!m_ranking.offered(m_start + 1h));
    useTheLaptop();
    QVERIFY(!m_ranking.offered(m_start + 1h));
    // Chosen by hand: the user knows.
    init();
    allAnswer();
    m_ranking.choose(kHome);
    m_ranking.noteSilence(kHome, m_start + 1s);
    QVERIFY(!m_ranking.offered(m_start + 1h));
}

void CollectorRankingTest::usesTheStandInOnceTheUserSaysSo()
{
    allAnswer();
    m_ranking.setStandIn(kLaptop, m_start + 1s);
    QCOMPARE(m_ranking.current(m_start + 1s), kHome); // it answers
    m_ranking.noteSilence(kHome, m_start + 5s);
    QCOMPARE(m_ranking.current(m_start + 5s), kLaptop);
    QCOMPARE(m_ranking.standIn(), kLaptop);
    // With both silent it stays where it is.
    m_ranking.noteSilence(kLaptop, m_start + 6s);
    QCOMPARE(m_ranking.current(m_start + 1h), kLaptop);
    // The main one cannot stand in for itself, nor can a stranger.
    m_ranking.setStandIn(kHome, m_start + 1h);
    QVERIFY(!m_ranking.standIn());
    m_ranking.setStandIn(made("another"), m_start + 1h);
    QVERIFY(!m_ranking.standIn());
}

void CollectorRankingTest::offersAThirdOne()
{
    useTheLaptop();
    m_ranking.noteSilence(kLaptop, m_start + 1min);
    QCOMPARE(m_ranking.current(m_start + 1min), kLaptop);
    QCOMPARE(m_ranking.offered(m_start + 1min), kOffice);
    m_ranking.setStandIn(kOffice, m_start + 2min);
    QCOMPARE(m_ranking.current(m_start + 2min), kOffice);
}

void CollectorRankingTest::goesBackAfterASteadyMinute()
{
    useTheLaptop();
    const Time back = m_start + 10min;
    m_ranking.noteAnswer(kHome, back);
    QCOMPARE(m_ranking.current(back), kLaptop);
    QCOMPARE(m_ranking.nextLook(back), back + CollectorRanking::kSteady);
    m_ranking.noteAnswer(kHome, back + 30s); // again and again: it goes on since the first
    QCOMPARE(m_ranking.current(back + 59s), kLaptop);
    QCOMPARE(m_ranking.current(back + 60s), kHome);
    QVERIFY(!m_ranking.nextLook(back + 60s));

    // At once when the laptop goes.
    init();
    useTheLaptop();
    m_ranking.noteAnswer(kHome, back);
    m_ranking.noteSilence(kLaptop, back + 1s);
    QCOMPARE(m_ranking.current(back + 1s), kHome);
}

void CollectorRankingTest::startsTheMinuteAgainAfterASilence()
{
    useTheLaptop();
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

// The yes outlives a restart. The main one gets a moment to answer first.
void CollectorRankingTest::takesTheMainOneFirstAfterARestart()
{
    m_ranking.setStandIn(kLaptop, m_start);
    m_ranking.noteAnswer(kLaptop, m_start + 10ms);
    QCOMPARE(m_ranking.current(m_start + 10ms), kHome);
    QCOMPARE(m_ranking.nextLook(m_start + 10ms), m_start + CollectorRanking::kFirstWait);
    m_ranking.noteAnswer(kHome, m_start + 200ms);
    QCOMPARE(m_ranking.current(m_start + 200ms), kHome);

    init();
    m_ranking.setStandIn(kLaptop, m_start);
    m_ranking.noteAnswer(kLaptop, m_start + 10ms);
    QCOMPARE(m_ranking.current(m_start + 2999ms), kHome);
    QCOMPARE(m_ranking.current(m_start + 3s), kLaptop);

    // Known to be silent, there is nothing to wait for.
    init();
    m_ranking.setStandIn(kLaptop, m_start);
    m_ranking.noteAnswer(kLaptop, m_start + 10ms);
    m_ranking.noteSilence(kHome, m_start + 20ms);
    QCOMPARE(m_ranking.current(m_start + 20ms), kLaptop);
}

void CollectorRankingTest::endsTheYesOnceTheMainOneIsBack()
{
    useTheLaptop();
    const Time back = m_start + 10min;
    m_ranking.noteAnswer(kHome, back);
    QVERIFY(!m_ranking.isStandInOver(back + 59s));
    QCOMPARE(m_ranking.current(back + 60s), kHome);
    QVERIFY(m_ranking.isStandInOver(back + 60s));

    // The other program saw that the main one is away, and here it still seems to answer.
    init();
    allAnswer();
    QCOMPARE(m_ranking.current(m_start), kHome);
    const Time yes = m_start + 1h;
    m_ranking.setStandIn(kLaptop, yes);
    QCOMPARE(m_ranking.current(yes), kHome);
    QVERIFY(!m_ranking.isStandInOver(yes + 20s));
    QCOMPARE(m_ranking.nextLook(yes), yes + CollectorRanking::kSteady);
    m_ranking.noteSilence(kHome, yes + 21s);
    QCOMPARE(m_ranking.current(yes + 21s), kLaptop);
    QVERIFY(!m_ranking.isStandInOver(yes + 1h));
}

void CollectorRankingTest::goesBackAtOnceWhenAsked()
{
    useTheLaptop();
    m_ranking.setStandIn(std::nullopt, m_start + 1min);
    QCOMPARE(m_ranking.current(m_start + 1min), kHome); // also while it is silent
    QCOMPARE(m_ranking.offered(m_start + 1min), kOffice);
}

void CollectorRankingTest::staysWithTheOneChosenByHand()
{
    allAnswer();
    QCOMPARE(m_ranking.current(m_start), kHome);
    m_ranking.choose(kLaptop);
    QVERIFY(!m_ranking.isAutomatic());
    QCOMPARE(m_ranking.current(m_start + 1s), kLaptop);
    m_ranking.noteSilence(kLaptop, m_start + 2s);
    QCOMPARE(m_ranking.current(m_start + 1h), kLaptop);
    QVERIFY(!m_ranking.nextLook(m_start + 2s));
    m_ranking.chooseAutomatically(m_start + 1h);
    QVERIFY(m_ranking.isAutomatic());
    QCOMPARE(m_ranking.current(m_start + 1h), kHome); // at once: the user asked
    m_ranking.choose(made("another"));
    QVERIFY(m_ranking.isAutomatic());
}

void CollectorRankingTest::followsANewMainOneAtOnce()
{
    useTheLaptop();
    m_ranking.setOrder({kOffice, kHome, kLaptop}, m_start + 1min);
    m_ranking.setStandIn(std::nullopt, m_start + 1min); // as the list says then
    QCOMPARE(m_ranking.current(m_start + 1min), kOffice);
    // The stand-in itself becomes the main one.
    init();
    useTheLaptop();
    m_ranking.setOrder({kLaptop, kHome, kOffice}, m_start + 1min);
    QVERIFY(!m_ranking.standIn());
    QCOMPARE(m_ranking.current(m_start + 1min), kLaptop);
    m_ranking.noteAnswer(kHome, m_start + 2min);
    QCOMPARE(m_ranking.current(m_start + 1h), kLaptop);
}

void CollectorRankingTest::forgetsOneThatIsGone()
{
    allAnswer();
    m_ranking.choose(kHome);
    QCOMPARE(m_ranking.current(m_start), kHome);
    m_ranking.setOrder({kOffice, kLaptop}, m_start + 1s);
    QVERIFY(m_ranking.isAutomatic());
    QCOMPARE(m_ranking.current(m_start + 1s), kOffice);
    m_ranking.noteSilence(kOffice, m_start + 2s);
    m_ranking.setStandIn(kLaptop, m_start + 3s);
    QCOMPARE(m_ranking.current(m_start + 3s), kLaptop);
    m_ranking.setOrder({kOffice}, m_start + 4s);
    QVERIFY(!m_ranking.standIn());
    QCOMPARE(m_ranking.current(m_start + 4s), kOffice);
    m_ranking.setOrder({}, m_start + 5s);
    QVERIFY(m_ranking.current(m_start + 5s).isNull());
}

// What answered before it is not taken to have answered all the while.
void CollectorRankingTest::beginsAgainAfterAPause()
{
    useTheLaptop();
    m_ranking.noteAnswer(kHome, m_start + 30s);
    QCOMPARE(m_ranking.current(m_start + 40s), kLaptop);
    m_ranking.forgetAnswers(m_start + 40s);
    const Time later = m_start + 5h;
    QCOMPARE(m_ranking.current(later), kLaptop);
    QVERIFY(!m_ranking.isStandInOver(later));
    QVERIFY(!m_ranking.offered(later));

    m_ranking.forgetAnswers(later);
    m_ranking.noteAnswer(kLaptop, later + 10ms);
    m_ranking.noteSilence(kHome, later + 20ms);
    QCOMPARE(m_ranking.current(later + 20ms), kLaptop);
    QVERIFY(!m_ranking.isStandInOver(later + 1h));
    // Without the yes it is as after a start: the main one, and the question after ten seconds.
    m_ranking.setStandIn(std::nullopt, later + 1min);
    m_ranking.forgetAnswers(later + 1h);
    m_ranking.noteAnswer(kOffice, later + 1h);
    m_ranking.noteSilence(kHome, later + 1h + 5s);
    QVERIFY(!m_ranking.offered(later + 1h + 14s));
    QCOMPARE(m_ranking.offered(later + 1h + 15s), kOffice);
}

QTEST_GUILESS_MAIN(CollectorRankingTest)
#include "tst_collectorranking.moc"
