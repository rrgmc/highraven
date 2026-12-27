#include "platform/core/SystemLoad.h"
#include "support/Wait.h"

#include <QElapsedTimer>

using namespace highraven;
using namespace Qt::StringLiterals;

class SystemLoadTest : public QObject
{
    Q_OBJECT

private slots:
    void sharesOfTheProcessor_data()
    {
        QTest::addColumn<CpuTimes>("before");
        QTest::addColumn<CpuTimes>("now");
        QTest::addColumn<std::optional<int>>("share");
        const CpuTimes before{100, 1000};
        const auto row = [&](const char *name, const CpuTimes &now, std::optional<int> share) {
            QTest::newRow(name) << before << now << share;
        };
        row("nothing to do", {100, 1200}, 0);
        row("a quarter", {150, 1200}, 25);
        row("rounded", {101, 1003}, 33);
        row("rounded up", {102, 1003}, 67);
        row("all of it", {300, 1200}, 100);
        // Linux's waiting time can go back a little, and then more was done than time went by.
        row("more than all", {310, 1200}, 100);
        // That is not known, and not 0.
        row("no time went by", {100, 1000}, std::nullopt);
        row("a counter began again", {150, 7}, std::nullopt);
        row("the busy one began again", {7, 1200}, std::nullopt);
    }
    void sharesOfTheProcessor()
    {
        QFETCH(const CpuTimes, before);
        QFETCH(const CpuTimes, now);
        QFETCH(const std::optional<int>, share);
        QCOMPARE(cpuShare(before, now), share);
    }

    void sharesOfTheMemory()
    {
        QCOMPARE(memoryShare({0, 16}), std::optional(0));
        QCOMPARE(memoryShare({10, 16}), std::optional(63));
        QCOMPARE(memoryShare({16, 16}), std::optional(100));
        QCOMPARE(memoryShare({0, 0}), std::nullopt);
        // In bytes, of a large server.
        QCOMPARE(memoryShare({quint64(3) << 40, quint64(4) << 40}), std::optional(75));
    }

    void readsStat()
    {
        // Of Linux 6.8, on two cores. The time of guests is in the first two numbers already.
        const QByteArray text = "cpu  4705 150 1120 16250 520 0 45 10 300 20\n"
                                "cpu0 2300 70 560 8125 260 0 25 5 150 10\n"
                                "cpu1 2405 80 560 8125 260 0 20 5 150 10\n"
                                "intr 114930548 113199788 3 0 5 263 0 4\n"
                                "ctxt 1990473\n";
        const auto times = cpuTimesOfStat(text);
        QVERIFY(times);
        QCOMPARE(times->busy, quint64(4705 + 150 + 1120 + 45 + 10));
        QCOMPARE(times->total, quint64(4705 + 150 + 1120 + 16250 + 520 + 45 + 10));
        // An old kernel has fewer numbers.
        QCOMPARE(cpuTimesOfStat("cpu  1 2 3 4\n"), std::optional(CpuTimes{6, 10}));
    }

    void refusesAnotherStat_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("one core") << QByteArray("cpu0 1 2 3 4 5\n");
        QTest::newRow("too short") << QByteArray("cpu  1 2 3\n");
        QTest::newRow("no number") << QByteArray("cpu  1 2 x 4 5\n");
        QTest::newRow("cut") << QByteArray("cpu  1 2 3 4 5");
    }
    void refusesAnotherStat()
    {
        QFETCH(const QByteArray, text);
        QCOMPARE(cpuTimesOfStat(text), std::nullopt);
    }

    void readsMeminfo()
    {
        const QByteArray text = "MemTotal:       16303428 kB\n"
                                "MemFree:          412312 kB\n"
                                "MemAvailable:    9781000 kB\n"
                                "Buffers:          301220 kB\n";
        QCOMPARE(
            memoryUseOfMeminfo(text),
            std::optional(MemoryUse{quint64(16303428 - 9781000) * 1024, quint64(16303428) * 1024}));
        QCOMPARE(memoryShare(*memoryUseOfMeminfo(text)), std::optional(40));
    }

    void refusesAnotherMeminfo_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("nothing available") << QByteArray("MemTotal: 100 kB\nMemFree: 10 kB\n");
        QTest::newRow("no total") << QByteArray("MemAvailable: 100 kB\n");
        QTest::newRow("no number") << QByteArray("MemTotal: x kB\nMemAvailable: 1 kB\n");
        QTest::newRow("no value") << QByteArray("MemTotal:\nMemAvailable: 1 kB\n");
        QTest::newRow("no memory") << QByteArray("MemTotal: 0 kB\nMemAvailable: 0 kB\n");
        QTest::newRow("more than all") << QByteArray("MemTotal: 1 kB\nMemAvailable: 2 kB\n");
    }
    void refusesAnotherMeminfo()
    {
        QFETCH(const QByteArray, text);
        QCOMPARE(memoryUseOfMeminfo(text), std::nullopt);
    }

    // What this computer says.
    void readsThisComputer()
    {
        const auto before = readCpuTimes();
        QVERIFY(before);
        QVERIFY(before->total > before->busy);
        // The counters move about 100 times a second.
        std::optional<int> cpu;
        QTRY_VERIFY((cpu = cpuShare(*before, readCpuTimes().value_or(CpuTimes()))));
        QVERIFY2(*cpu >= 0 && *cpu <= 100, qPrintable(QString::number(*cpu)));
        const auto memory = readMemoryUse();
        QVERIFY(memory);
        QVERIFY(memory->total >= quint64(64) << 20);
        const auto share = memoryShare(*memory);
        QVERIFY(share);
        QVERIFY2(*share > 0 && *share <= 100, qPrintable(QString::number(*share)));

        constexpr int times = 1000;
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < times; ++i) {
            readCpuTimes();
            readMemoryUse();
        }
        qInfo("CPU %d%%, memory %d%%; a reading takes %.1f us", *cpu, *share,
              double(timer.nsecsElapsed()) / times / 1000);
    }
};

QTEST_GUILESS_MAIN(SystemLoadTest)
#include "tst_systemload.moc"
