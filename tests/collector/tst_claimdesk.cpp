#include "collector/ClaimDesk.h"

#include <QTest>

#include <memory>

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

constexpr qint64 kNotice = 7;
constexpr qint64 kLaptop = 1;
constexpr qint64 kDesktop = 2;
constexpr qint64 kServer = 3;

using Idle = std::optional<std::chrono::milliseconds>;

bool hasToWait(const ClaimDesk::Verdict &verdict)
{
    return verdict.wait && !verdict.show;
}

bool isToShow(const ClaimDesk::Verdict &verdict)
{
    return !verdict.wait && verdict.show;
}

bool isNotToShow(const ClaimDesk::Verdict &verdict)
{
    return !verdict.wait && !verdict.show;
}

} // namespace

// Which machine shows a notice (docs/collector.md, "The computer in use"), by a clock that only the
// test moves.
class ClaimDeskTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_now = ClaimDesk::Time(1000h);
        m_desk = std::make_unique<ClaimDesk>(ClaimDesk::Timing(), [this] { return m_now; });
    }
    void theOneInUseShowsIt();
    void itDoesNotMatterWhoAsksFirst();
    void oneWinsATie();
    void whoCannotTellShowsItToo();
    void nobodyShowsWhatWasShown_data();
    void nobodyShowsWhatWasShown();
    void theWinnerKeepsItsYes();
    void tooLate();
    void theNextOneWhenTheWinnerIsGone();
    void aLateOneWhenNobodyHasWon();
    void theWinnerCanAskAgain();
    void eachNoticeOnItsOwn();
    void keepsOnlySoMany();

private:
    ClaimDesk::Verdict ask(qint64 machine, Idle idle, qint64 notice = kNotice)
    {
        return m_desk->claim(notice, {machine, idle, false});
    }

    ClaimDesk::Time m_now;
    std::unique_ptr<ClaimDesk> m_desk;
};

void ClaimDeskTest::theOneInUseShowsIt()
{
    const auto first = ask(kLaptop, 60s);
    QVERIFY(hasToWait(first));
    QVERIFY(*first.wait == 1500ms);
    m_now += 400ms;
    QVERIFY(*ask(kDesktop, 2s).wait == 1100ms);
    QVERIFY(hasToWait(ask(kServer, 5h)));
    QCOMPARE(m_desk->claimants(kNotice), 3);
    m_now += 1099ms + 500us; // whoever asks at the time it was told is never too early
    QVERIFY(*ask(kLaptop, 60s).wait == 1ms);
    m_now += 1ms;
    QVERIFY(isToShow(ask(kDesktop, 3s)));
    QVERIFY(isNotToShow(ask(kLaptop, 61s)));
    QVERIFY(isNotToShow(ask(kServer, 5h)));
}

void ClaimDeskTest::itDoesNotMatterWhoAsksFirst()
{
    // The desktop was used 1 s after the laptop, but asks so late that its number is the larger
    // one.
    ask(kLaptop, 1100ms);
    m_now += 1200ms;
    ask(kDesktop, 1300ms);
    m_now += 300ms;
    QVERIFY(hasToWait(ask(kLaptop, 0ms))); // too late for that
    QVERIFY(isToShow(ask(kDesktop, 1600ms)));
    QVERIFY(isNotToShow(ask(kLaptop, 0ms)));
}

void ClaimDeskTest::oneWinsATie()
{
    ask(kDesktop, 5s);
    ask(kLaptop, 5s);
    m_now += 1500ms;
    QVERIFY(hasToWait(ask(kLaptop, 5s)));
    QVERIFY(isToShow(ask(kDesktop, 5s)));
    QVERIFY(isNotToShow(ask(kLaptop, 5s)));
}

void ClaimDeskTest::whoCannotTellShowsItToo()
{
    ask(kServer, std::nullopt);
    ask(kLaptop, 1s);
    ask(kDesktop, 2s);
    m_now += 1500ms;
    QVERIFY(isToShow(ask(kServer, std::nullopt)));
    QVERIFY(isToShow(ask(kLaptop, 1s)));
    QVERIFY(isNotToShow(ask(kDesktop, 2s)));
}

void ClaimDeskTest::nobodyShowsWhatWasShown_data()
{
    QTest::addColumn<int>("after");
    QTest::newRow("first") << 0;
    QTest::newRow("while they wait") << 700;
    QTest::newRow("before the winner has heard") << 1600;
}

void ClaimDeskTest::nobodyShowsWhatWasShown()
{
    QFETCH(const int, after);
    if (after > 0) {
        ask(kLaptop, 1s);
        ask(kServer, std::nullopt);
        m_now += std::chrono::milliseconds(after);
    }
    QVERIFY(isNotToShow(m_desk->claim(kNotice, {kDesktop, std::nullopt, true})));
    QVERIFY(isNotToShow(ask(kLaptop, 1s)));
    QVERIFY(isNotToShow(ask(kServer, std::nullopt)));
    m_now += 5s;
    QVERIFY(isNotToShow(ask(kLaptop, 1s)));
}

// What another machine says does not take it away.
void ClaimDeskTest::theWinnerKeepsItsYes()
{
    ask(kLaptop, 1s);
    ask(kDesktop, 60s);
    m_now += 1500ms;
    QVERIFY(isToShow(ask(kLaptop, 1s)));
    QVERIFY(isNotToShow(m_desk->claim(kNotice, {kServer, std::nullopt, true})));
    QVERIFY(isToShow(ask(kLaptop, 1s))); // the first answer was lost
    QVERIFY(isNotToShow(ask(kDesktop, 60s)));
    QVERIFY(isNotToShow(m_desk->claim(kNotice, {kLaptop, std::nullopt, true})));
    QVERIFY(isNotToShow(ask(kLaptop, 1s)));
}

void ClaimDeskTest::tooLate()
{
    ask(kLaptop, 60s);
    m_now += 1500ms;
    QVERIFY(isToShow(ask(kLaptop, 60s)));
    QVERIFY(isNotToShow(ask(kDesktop, 0s)));
    m_now += 9min; // it was asleep
    QVERIFY(isNotToShow(ask(kServer, std::nullopt)));
}

void ClaimDeskTest::theNextOneWhenTheWinnerIsGone()
{
    ask(kLaptop, 1s);
    ask(kDesktop, 60s);
    ask(kServer, 90s);
    m_now += 1500ms;
    QVERIFY(*ask(kDesktop, 60s).wait == 250ms);
    m_now += 900ms;
    QVERIFY(*ask(kDesktop, 60s).wait == 100ms);
    m_now += 100ms;
    QVERIFY(isToShow(ask(kDesktop, 60s)));
    QVERIFY(isNotToShow(ask(kServer, 60s)));
}

void ClaimDeskTest::aLateOneWhenNobodyHasWon()
{
    ask(kLaptop, 1s); // and is never heard of again
    m_now += 1min;
    QVERIFY(isToShow(ask(kDesktop, 1h)));
    QVERIFY(isNotToShow(ask(kServer, 0s)));
}

// Its Watcher started again and does not know that it has asked.
void ClaimDeskTest::theWinnerCanAskAgain()
{
    ask(kLaptop, 1s);
    QVERIFY(hasToWait(ask(kLaptop, 1s)));
    QCOMPARE(m_desk->claimants(kNotice), 1);
    m_now += 1500ms;
    QVERIFY(isToShow(ask(kLaptop, 1s)));
    QCOMPARE(m_desk->claimants(kNotice), 0);
    QVERIFY(isToShow(ask(kLaptop, 1s)));
}

void ClaimDeskTest::eachNoticeOnItsOwn()
{
    ask(kLaptop, 1s, 1);
    m_now += 1500ms;
    QVERIFY(hasToWait(ask(kDesktop, 1s, 2)));
    QVERIFY(isToShow(ask(kLaptop, 1s, 1)));
    m_now += 1500ms;
    QVERIFY(isToShow(ask(kDesktop, 1s, 2)));
}

void ClaimDeskTest::keepsOnlySoMany()
{
    const auto isKnown = [this](qint64 notice) { return m_desk->claimants(notice) > 0; };
    const qint64 last = qint64(ClaimDesk::kMaxNotices);
    for (qint64 notice = 1; notice <= last; ++notice)
        ask(kLaptop, 1s, notice);
    QVERIFY(isKnown(1));
    ask(kDesktop, 1s, 1); // one that is known takes no room
    QCOMPARE(m_desk->claimants(1), 2);
    ask(kLaptop, 1s, last + 1);
    QVERIFY(!isKnown(1));
    QVERIFY(isKnown(2));
    QVERIFY(isKnown(last + 1));
    m_now += 16min;
    ask(kLaptop, 1s, last + 2);
    QVERIFY(!isKnown(last + 1));
    QVERIFY(isKnown(last + 2));
}

QTEST_GUILESS_MAIN(ClaimDeskTest)
#include "tst_claimdesk.moc"
