#include "TestBoard.h"
#include "collector/PhoneDesk.h"
#include "support/Wait.h"

#include <QRegularExpression>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

#include <memory>
#include <optional>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using Ids = QList<qint64>;

NoticeRules onlyWhenAway()
{
    NoticeRules rules;
    rules.phones = NoticeRules::Phones::Away;
    return rules;
}

} // namespace

// Whether phones get a notice (docs/collector.md, "Phones only when away"), by a clock that only
// the test moves. The desk's own timer goes by it too, and so finds nothing to do but what was
// decided already: the test calls look().
class PhoneDeskTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void alwaysGoesAtOnce();
    void goesByTheLatestInput_data();
    void goesByTheLatestInput();
    void goesWithNoClaimInTime();
    void waitsForTheOthersAfterALateClaim();
    void looksOnce();
    void keepsTheOrder();
    void leavesOutWhatWasHeldBack();
    void anOldOneHoldsUpNothing();
    void theSystemsTimeDoesNotMatter();
    void aRestartSendsWhatWasUndecided();
    void turningItOffSendsWhatWasUndecided();
    void takesANewLimitAtOnce();
    void leavesATransactionOfOthersAlone();
    void triesAgainAfterAFailure();
    void comesByItself();

private:
    void openDesk(const NoticeRules &rules, const PhoneDesk::Timing &timing = {})
    {
        m_desk = std::make_unique<PhoneDesk>(**m_board, rules, timing, [this] { return m_now; });
    }
    qint64 tell()
    {
        Notice notice;
        notice.kind = u"needs_input"_s;
        notice.time = m_board->time();
        notice.sessionId = u"claude:s1"_s;
        return (*m_board)->addNotice(notice).id;
    }
    // Those that phones get.
    Ids got(qint64 after = 0)
    {
        Ids ids;
        const QList<Notice> notices = (*m_board)->phoneNoticesAfter(after);
        for (const Notice &notice : notices)
            ids.append(notice.id);
        return ids;
    }
    void pass(std::chrono::milliseconds time)
    {
        m_now += time;
        m_desk->look();
    }
    void runBeside(const QString &statement);

    PhoneDesk::Time m_now;
    std::unique_ptr<TestBoard> m_board;
    std::unique_ptr<PhoneDesk> m_desk;
};

void PhoneDeskTest::init()
{
    m_desk.reset();
    m_now = PhoneDesk::Time(1000h);
    m_board = std::make_unique<TestBoard>(Rules(), QTimeZone::UTC, onlyWhenAway());
    openDesk(onlyWhenAway());
}

void PhoneDeskTest::runBeside(const QString &statement)
{
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"beside"_s);
        database.setDatabaseName(m_board->file());
        QVERIFY(database.open());
        QSqlQuery query(database);
        QVERIFY2(query.exec(statement), qPrintable(query.lastError().text()));
    }
    QSqlDatabase::removeDatabase(u"beside"_s);
}

void PhoneDeskTest::alwaysGoesAtOnce()
{
    m_desk.reset();
    m_board->reopen(NoticeRules());
    openDesk(NoticeRules());
    const QSignalSpy decided(&**m_board, &Board::phonesDecided);
    const qint64 id = tell();
    QCOMPARE(got(), Ids{id}); // with no look of the desk
    QCOMPARE((*m_board)->newestPhoneNoticeId(), id);
    m_desk->claimed(id, 0ms);
    pass(1h);
    QCOMPARE(got(), Ids{id});
    QCOMPARE(decided.count(), 0);
}

void PhoneDeskTest::goesByTheLatestInput_data()
{
    using Idles = QList<std::optional<std::chrono::milliseconds>>;
    QTest::addColumn<Idles>("idles");
    QTest::addColumn<bool>("goes");
    QTest::newRow("in use") << Idles{0ms} << false;
    QTest::newRow("used 4 minutes ago") << Idles{4min} << false;
    QTest::newRow("used 5 minutes ago") << Idles{5min} << true;
    QTest::newRow("one of several in use") << Idles{3h, 10s, 20min} << false;
    QTest::newRow("none of several in use") << Idles{3h, 6min, 20min} << true;
    QTest::newRow("cannot tell") << Idles{std::nullopt} << true;
    QTest::newRow("one cannot tell, one in use") << Idles{std::nullopt, 10s} << false;
    QTest::newRow("one cannot tell, one not in use") << Idles{10min, std::nullopt} << true;
}

void PhoneDeskTest::goesByTheLatestInput()
{
    QFETCH(const QList<std::optional<std::chrono::milliseconds>>, idles);
    QFETCH(const bool, goes);
    const QSignalSpy decided(&**m_board, &Board::phonesDecided);
    const qint64 id = tell();
    QCOMPARE(got(), Ids());
    for (const auto &idle : idles) {
        m_desk->claimed(id, idle);
        pass(200ms);
    }
    // The first claim began the wait, as it does for the computers.
    pass(1499ms - idles.size() * 200ms);
    QCOMPARE(got(), Ids());
    QCOMPARE(decided.count(), 0);
    pass(1ms);
    QCOMPARE(decided.count(), 1);
    QCOMPARE(got(), goes ? Ids{id} : Ids());
    QCOMPARE((*m_board)->newestPhoneNoticeId(), id); // held back, it is behind too
    pass(1h);
    QCOMPARE(got(), goes ? Ids{id} : Ids());
    QCOMPARE(decided.count(), 1);
}

void PhoneDeskTest::goesWithNoClaimInTime()
{
    const qint64 id = tell();
    pass(4999ms);
    QCOMPARE(got(), Ids());
    pass(1ms);
    QCOMPARE(got(), Ids{id});
}

// It goes by the first claim, as the computers do, and never waits for long.
void PhoneDeskTest::waitsForTheOthersAfterALateClaim()
{
    const qint64 id = tell();
    pass(4900ms);
    m_desk->claimed(id, 10min);
    pass(1000ms);
    QCOMPARE(got(), Ids());
    m_desk->claimed(id, 1s); // another one, in time
    pass(499ms);
    QVERIFY(!(*m_board)->undecidedForPhones().isEmpty());
    pass(1ms);
    QVERIFY((*m_board)->undecidedForPhones().isEmpty());
    QCOMPARE(got(), Ids());
}

void PhoneDeskTest::looksOnce()
{
    // Whoever leaves the desk just after it does not get it.
    const qint64 atTheDesk = tell();
    m_desk->claimed(atTheDesk, 0ms);
    pass(1500ms);
    pass(10min);
    m_desk->claimed(atTheDesk, 10min);
    pass(10s);
    QCOMPARE(got(), Ids());

    // And a claim that comes too late changes nothing, also when the desk has not looked yet.
    const qint64 away = tell();
    m_desk->claimed(away, 10min);
    m_now += 1500ms;
    m_desk->claimed(away, 0ms);
    pass(0ms);
    QCOMPARE(got(), Ids{away});
    m_desk->claimed(away, 0ms);
    pass(10s);
    QCOMPARE(got(), Ids{away});
    m_desk->claimed(999, 0ms); // nobody's
}

// A later notice waits for the earlier one, or a phone's Last-Event-ID would skip that.
void PhoneDeskTest::keepsTheOrder()
{
    const qint64 first = tell();
    pass(2s);
    const qint64 second = tell();
    m_desk->claimed(second, 10min);
    pass(1500ms);
    QCOMPARE((*m_board)->undecidedForPhones(), Ids{first});
    QCOMPARE(got(), Ids());
    QCOMPARE((*m_board)->newestPhoneNoticeId(), first - 1);
    pass(1500ms);
    QCOMPARE(got(), (Ids{first, second}));
    QCOMPARE(got(first), Ids{second});
}

void PhoneDeskTest::leavesOutWhatWasHeldBack()
{
    const qint64 first = tell();
    pass(5s);
    const qint64 held = tell();
    m_desk->claimed(held, 0ms);
    pass(1500ms);
    const qint64 last = tell();
    pass(5s);
    QCOMPARE(got(), (Ids{first, last}));
    QCOMPARE((*m_board)->noticesAfter(0).size(), 3); // for the computers it is there

    // For good, also with another setting and after a restart.
    m_desk.reset();
    m_board->reopen(NoticeRules());
    openDesk(NoticeRules());
    pass(5s);
    QCOMPARE(got(), (Ids{first, last}));
}

// One that is no news any more is told to nobody, and so holds up nobody.
void PhoneDeskTest::anOldOneHoldsUpNothing()
{
    tell();
    m_board->setTime(kNoon + 61min);
    const qint64 news = tell();
    m_desk->claimed(news, std::nullopt);
    m_now += 1500ms;
    // As the desk will, but only for the later one.
    (*m_board)->decidePhones({{news, true}});
    QCOMPARE(got(), Ids{news});
    pass(5s);
    QCOMPARE(got(), Ids{news});
    QVERIFY((*m_board)->undecidedForPhones().isEmpty());
}

void PhoneDeskTest::theSystemsTimeDoesNotMatter()
{
    const qint64 first = tell();
    m_desk->claimed(first, 1s);
    m_board->setTime(kNoon - 3h);
    const qint64 second = tell();
    pass(1500ms);
    QCOMPARE((*m_board)->undecidedForPhones(), Ids{second}); // still in time, and not before
    m_board->setTime(kNoon + 10min);
    pass(3500ms);
    QVERIFY((*m_board)->undecidedForPhones().isEmpty());
    m_board->setTime(kNoon - 3h);
    QCOMPARE(got(), Ids{second});
}

void PhoneDeskTest::aRestartSendsWhatWasUndecided()
{
    const qint64 held = tell();
    m_desk->claimed(held, 0ms);
    pass(1500ms);
    const qint64 undecided = tell();
    m_desk->claimed(undecided, 0ms); // which the restart forgets
    m_desk.reset();
    m_board->reopen();
    QCOMPARE(got(), Ids());
    QCOMPARE((*m_board)->newestPhoneNoticeId(), undecided - 1);
    const QSignalSpy decided(&**m_board, &Board::phonesDecided);
    openDesk(onlyWhenAway());
    QCOMPARE(decided.count(), 0); // once those who send it are there
    QTRY_COMPARE(decided.count(), 1);
    QCOMPARE(got(), Ids{undecided});
}

void PhoneDeskTest::turningItOffSendsWhatWasUndecided()
{
    const qint64 id = tell();
    m_desk->claimed(id, 0ms);
    (*m_board)->setRules(Rules(), NoticeRules());
    m_desk->setRules(NoticeRules());
    QTRY_COMPARE(got(), Ids{id});
    const qint64 next = tell();
    QCOMPARE(got(), (Ids{id, next}));

    // On again, it is for the next one.
    (*m_board)->setRules(Rules(), onlyWhenAway());
    m_desk->setRules(onlyWhenAway());
    const qint64 last = tell();
    QCOMPARE(got(), (Ids{id, next}));
    pass(5s);
    QCOMPARE(got(), (Ids{id, next, last}));
}

void PhoneDeskTest::takesANewLimitAtOnce()
{
    const qint64 id = tell();
    m_desk->claimed(id, 2min);
    NoticeRules rules = onlyWhenAway();
    rules.awayAfter = 1min;
    m_desk->setRules(rules);
    pass(1500ms);
    QCOMPARE(got(), Ids{id});
}

// The poller of the forges tells its notices in the middle of one.
void PhoneDeskTest::leavesATransactionOfOthersAlone()
{
    const qint64 first = tell();
    m_now += 5s;
    qint64 second = 0;
    {
        Store::Transaction transaction(m_board->store());
        second = tell();
        QCOMPARE((*m_board)->undecidedForPhones(), (Ids{first, second}));
        transaction.commit();
    }
    m_desk->claimed(second, 0ms); // it is known at once
    QTRY_COMPARE(got(), Ids{first});
    pass(1500ms);
    QCOMPARE(got(), Ids{first});
    QVERIFY((*m_board)->undecidedForPhones().isEmpty());
}

// What was decided stays so, and nothing waits for good.
void PhoneDeskTest::triesAgainAfterAFailure()
{
    const qint64 held = tell();
    const qint64 sent = tell();
    m_desk->claimed(held, 0ms);
    m_desk->claimed(sent, 1h);
    runBeside(u"CREATE TRIGGER broken BEFORE UPDATE ON notices "
              "BEGIN SELECT RAISE(ABORT, 'broken'); END"_s);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^cannot decide whether phones"_s));
    pass(1500ms);
    QCOMPARE((*m_board)->undecidedForPhones(), (Ids{held, sent}));
    runBeside(u"DROP TRIGGER broken"_s);
    m_desk->claimed(sent, 0ms);
    pass(10min); // which makes neither of them another case
    QCOMPARE(got(), Ids{sent});
    QVERIFY((*m_board)->undecidedForPhones().isEmpty());
}

// With the real clock and nobody's help.
void PhoneDeskTest::comesByItself()
{
    m_desk = std::make_unique<PhoneDesk>(**m_board, onlyWhenAway(),
                                         PhoneDesk::Timing{.firstClaim = 40ms, .gather = 20ms});
    const qint64 first = tell();
    QTRY_COMPARE(got(), Ids{first});
    const qint64 second = tell();
    m_desk->claimed(second, 1h);
    QTRY_COMPARE(got(), (Ids{first, second}));
}

QTEST_GUILESS_MAIN(PhoneDeskTest)
#include "tst_phonedesk.moc"
