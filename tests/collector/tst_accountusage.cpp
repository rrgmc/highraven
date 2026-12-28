#include "TestBoard.h"
#include "collector/MachineStore.h"

#include <QSignalSpy>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr qint64 kLaptop = 1;
constexpr qint64 kDesktop = 2;

UsageReading reading(Time at, int used, const QString &account = u"0a1b"_s)
{
    UsageReading reading;
    reading.agent = u"claude"_s;
    reading.accountId = account;
    reading.accountPlace = u"~/.claude-work"_s;
    reading.takenAt = at;
    UsageLimit limit;
    limit.minutes = 300;
    limit.used = used;
    limit.resetsAt = at + 2h;
    reading.limits = {limit};
    return reading;
}

UsageReading trouble(Time at, UsageReading::Trouble what = UsageReading::Trouble::NoAnswer)
{
    UsageReading none = reading(at, 0);
    none.limits.clear();
    none.trouble = what;
    return none;
}

} // namespace

// docs/collector.md, "Account usage".
class AccountUsageTest : public QObject
{
    Q_OBJECT

private:
    static void fromLaptop(TestBoard &board, const UsageReading &reading)
    {
        board->usage().take({reading}, kLaptop, u"laptop"_s);
    }
    static void fromDesktop(TestBoard &board, const UsageReading &reading)
    {
        board->usage().take({reading}, kDesktop, u"desktop"_s);
    }

private slots:
    void keepsTheNewestOverARestart()
    {
        TestBoard board;
        QVERIFY(board->usage().current().isEmpty());
        fromLaptop(board, reading(kNoon - 2min, 10));
        fromLaptop(board, reading(kNoon - 1min, 20));
        for (int i = 0; i < 2; ++i) {
            const QList<UsageReading> now = board->usage().current();
            QCOMPARE(now.size(), 1);
            QCOMPARE(now.first().limits.first().used, std::optional(20));
            QCOMPARE(now.first().machine, u"laptop"_s);
            QCOMPARE(now.first().accountPlace, u"~/.claude-work"_s);
            board.reopen();
        }
    }

    void takesNothingThatIsNotNewer()
    {
        TestBoard board;
        fromLaptop(board, reading(kNoon, 10));
        const QSignalSpy changed(&board->usage(), &AccountUsage::changed);
        fromLaptop(board, reading(kNoon, 20));
        fromLaptop(board, reading(kNoon - 1min, 30));
        fromLaptop(board, reading(kNoon - AccountUsage::kKeep - 1ms, 40, u"another"_s));
        QCOMPARE(changed.count(), 0);
        QCOMPARE(board->usage().current().size(), 1);
        QCOMPARE(board->usage().current().first().limits.first().used, std::optional(10));
        // Of one request the newest counts, wherever it is in it.
        board->usage().take({reading(kNoon + 2min, 60), reading(kNoon + 1min, 50)}, kLaptop,
                            u"laptop"_s);
        QCOMPARE(board->usage().current().first().limits.first().used, std::optional(60));
        QCOMPARE(changed.count(), 1);
    }

    void givesOneForEachAccount()
    {
        TestBoard board;
        fromLaptop(board, reading(kNoon - 2min, 10));
        fromDesktop(board, reading(kNoon - 1min, 20));
        fromLaptop(board, reading(kNoon - 3min, 30, u"another"_s));
        UsageReading codex = reading(kNoon - 3min, 40); // the same ID means nothing there
        codex.agent = u"codex"_s;
        fromLaptop(board, codex);
        const QList<UsageReading> now = board->usage().current();
        QCOMPARE(now.size(), 3);
        QCOMPARE(now.at(0).machine, u"desktop"_s);
        QCOMPARE(now.at(0).limits.first().used, std::optional(20));
        QCOMPARE(now.at(1).accountId, u"another"_s);
        QCOMPARE(now.at(2).agent, u"codex"_s);
        // The older of the two machines changes nothing for whoever listens.
        const QSignalSpy changed(&board->usage(), &AccountUsage::changed);
        fromLaptop(board, reading(kNoon - 90s, 15));
        QCOMPARE(changed.count(), 0);
    }

    void aTroubleHidesNoFreshReading()
    {
        TestBoard board;
        fromLaptop(board, reading(kNoon, 10));
        const QSignalSpy changed(&board->usage(), &AccountUsage::changed);
        fromDesktop(board, trouble(kNoon + 1min, UsageReading::Trouble::Unreadable));
        QCOMPARE(board->usage().current().first().machine, u"laptop"_s);
        board.setTime(kNoon + 30min);
        board->tick();
        QCOMPARE(changed.count(), 0);
        // Once it is old, time alone makes the newest count.
        board.setTime(kNoon + 30min + 1ms);
        board->tick();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(board->usage().current().first().trouble, UsageReading::Trouble::Unreadable);
        board->tick();
        QCOMPARE(changed.count(), 1);
        // From the same machine a trouble takes the place of the reading.
        fromLaptop(board, reading(kNoon + 31min, 20));
        fromLaptop(board, trouble(kNoon + 32min));
        QCOMPARE(board->usage().current().first().trouble, UsageReading::Trouble::NoAnswer);
    }

    void countsAClockAheadAsNow()
    {
        TestBoard board;
        fromLaptop(board, reading(kNoon + 10min, 10));
        QCOMPARE(board->usage().current().first().takenAt, kNoon + 10min);
        fromDesktop(board, reading(kNoon + 10min + 1ms, 20, u"another"_s));
        QCOMPARE(board->usage().current().last().takenAt, kNoon);
        // The next one of that machine still counts.
        board.setTime(kNoon + 1min);
        fromDesktop(board, reading(kNoon + 21min, 30, u"another"_s));
        QCOMPARE(board->usage().current().last().limits.first().used, std::optional(30));
    }

    void goesAfterAWeek()
    {
        TestBoard board;
        fromLaptop(board, reading(kNoon, 10));
        const QSignalSpy changed(&board->usage(), &AccountUsage::changed);
        board.setTime(kNoon + AccountUsage::kKeep);
        board->tick();
        QCOMPARE(board->usage().current().size(), 1);
        board.setTime(kNoon + AccountUsage::kKeep + 1ms);
        board->tick();
        QVERIFY(board->usage().current().isEmpty());
        QCOMPARE(changed.count(), 1);
        board.reopen();
        QVERIFY(board->usage().current().isEmpty());
    }

    void keepsOnlySoManyOfAMachine()
    {
        TestBoard board;
        fromDesktop(board, reading(kNoon - 2h, 10, u"desktops"_s));
        const int most = int(AccountUsage::kMostOfMachine);
        for (int i = 0; i < most + 5; ++i)
            fromLaptop(board, reading(kNoon - 1h + std::chrono::seconds(i), 20, u"a%1"_s.arg(i)));
        for (int i = 0; i < 2; ++i) {
            QStringList accounts;
            for (const UsageReading &one : board->usage().current())
                accounts.append(one.accountId);
            QCOMPARE(accounts.size(), most + 1);
            QVERIFY(accounts.contains(u"desktops"_s)); // the oldest, but another machine's
            QVERIFY(!accounts.contains(u"a4"_s) && accounts.contains(u"a5"_s));
            board.reopen();
        }
        // One that is known already takes no place of another.
        fromLaptop(board, reading(kNoon, 30, u"a5"_s));
        QCOMPARE(board->usage().current().size(), most + 1);
    }

    void goesWithItsMachine()
    {
        TestBoard board;
        fromLaptop(board, reading(kNoon - 1min, 10));
        fromDesktop(board, reading(kNoon, 20));
        const QSignalSpy changed(&board->usage(), &AccountUsage::changed);
        MachineStore(board.store()).remove(kDesktop, kNoon);
        board->usage().forget(kDesktop);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(board->usage().current().first().machine, u"laptop"_s);
        board.reopen();
        QCOMPARE(board->usage().current().size(), 1);
        QCOMPARE(board->usage().current().first().machine, u"laptop"_s);
    }

    void changesNothingWhenTheDatabaseFails()
    {
        TestBoard board;
        fromLaptop(board, reading(kNoon - 1min, 10));
        board.run(u"CREATE TRIGGER broken BEFORE INSERT ON usage_readings WHEN NEW.account_id = "
                  "'broken' BEGIN SELECT RAISE(ABORT, 'broken'); END"_s);
        const QSignalSpy changed(&board->usage(), &AccountUsage::changed);
        QVERIFY_THROWS_EXCEPTION(
            StoreError, board->usage().take({reading(kNoon, 20), reading(kNoon, 20, u"broken"_s)},
                                            kLaptop, u"laptop"_s));
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(board->usage().current().size(), 1);
            QCOMPARE(board->usage().current().first().limits.first().used, std::optional(10));
            if (i == 0) {
                QCOMPARE(changed.count(), 0);
                board.reopen();
            }
        }
    }
};

QTEST_GUILESS_MAIN(AccountUsageTest)
#include "tst_accountusage.moc"
