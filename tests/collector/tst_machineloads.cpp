#include "TestBoard.h"

#include <QSignalSpy>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// docs/collector.md, "Computer load".
class MachineLoadsTest : public QObject
{
    Q_OBJECT

private slots:
    void keepsTheNewestOfEach()
    {
        TestBoard board;
        QVERIFY(board->loads().current().isEmpty());
        QSignalSpy changed(&board->loads(), &MachineLoads::changed);
        board->loads().take({.cpu = 10, .memory = 40}, 2, u"laptop"_s);
        board->loads().take({.cpu = 20, .memory = 41}, 2, u"laptop"_s);
        // The names say the order, whatever their case, and not who came first.
        board->loads().take({.cpu = 30, .memory = {}}, 3, u"Desktop"_s);
        QCOMPARE(changed.count(), 3);
        const QList<MachineLoad> now = board->loads().current();
        QCOMPARE(now.size(), 2);
        QCOMPARE(now.at(0).machine, u"Desktop"_s);
        QCOMPARE(now.at(0).memory, std::nullopt);
        QCOMPARE(now.at(1).machine, u"laptop"_s);
        QCOMPARE(now.at(1).cpu, std::optional(20));
        QCOMPARE(now.at(1).takenAt, board.time());
        // In memory alone.
        board.reopen();
        QVERIFY(board->loads().current().isEmpty());
    }

    void keepsTheLastHour()
    {
        TestBoard board;
        const Time start = board.time();
        for (int minute = 0; minute <= 90; ++minute) {
            board.setTime(start + minute * 1min);
            board->loads().take({.cpu = minute}, 1, u"laptop"_s);
        }
        const QList<LoadReading> history = board->loads().withHistory().first().history;
        QCOMPARE(history.size(), 61);
        QCOMPARE(history.first(), (LoadReading{.takenAt = start + 30min, .cpu = 30}));
        QCOMPARE(history.last(), (LoadReading{.takenAt = start + 90min, .cpu = 90}));
        QVERIFY(board->loads().current().first().history.isEmpty());
    }

    // It counts from when it came in, whatever the clock of the computer says.
    void countsFromWhenItCame()
    {
        TestBoard board;
        MachineLoad load{.cpu = 10};
        load.machine = u"attic"_s;
        load.takenAt = board.time() + 5h;
        board->loads().take(load, 1, u"laptop"_s);
        QCOMPARE(board->loads().current().first().takenAt, board.time());
        QCOMPARE(board->loads().current().first().machine, u"laptop"_s);
    }

    // The old reading of a computer that stopped stays, with its age.
    void oneThatStopped()
    {
        TestBoard board;
        const Time then = board.time();
        board->loads().take({.cpu = 10}, 1, u"laptop"_s);
        board.setTime(board.time() + 24h);
        board->tick();
        QCOMPARE(board->loads().current().first().takenAt, then);
        QVERIFY(board->loads().current().first().isOldAt(board.time()));
    }

    void forgetsAMachine()
    {
        TestBoard board;
        board->loads().take({.cpu = 10}, 1, u"laptop"_s);
        board->loads().take({.cpu = 20}, 2, u"desktop"_s);
        const QSignalSpy changed(&board->loads(), &MachineLoads::changed);
        board->loads().forget(3);
        QCOMPARE(changed.count(), 0);
        board->loads().forget(1);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(board->loads().current().size(), 1);
        QCOMPARE(board->loads().current().first().machine, u"desktop"_s);
    }

    // One that was paired again has another ID.
    void pairedOnceMore()
    {
        TestBoard board;
        board->loads().take({.cpu = 10}, 1, u"laptop"_s);
        board->loads().take({.cpu = 20}, 2, u"laptop"_s);
        QCOMPARE(board->loads().current().size(), 2); // two computers with one name, for now
        board.setTime(board.time() + MachineLoad::kOld + 1s);
        board->loads().take({.cpu = 30}, 2, u"laptop"_s);
        QCOMPARE(board->loads().current().size(), 1);
        QCOMPARE(board->loads().current().first().cpu, std::optional(30));
        // One that was not heard before takes over the history.
        board.setTime(board.time() + MachineLoad::kOld + 1s);
        board->loads().take({.cpu = 40}, 3, u"laptop"_s);
        QCOMPARE(board->loads().current().size(), 1);
        const QList<LoadReading> history = board->loads().withHistory().first().history;
        QCOMPARE(history.size(), 3);
        QCOMPARE(history.first().cpu, std::optional(20));
        QCOMPARE(history.last().cpu, std::optional(40));
    }
};

QTEST_GUILESS_MAIN(MachineLoadsTest)
#include "tst_machineloads.moc"
