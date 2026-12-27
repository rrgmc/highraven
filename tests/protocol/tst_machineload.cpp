#include "protocol/MachineLoad.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class MachineLoadTest : public QObject
{
    Q_OBJECT

private slots:
    void goesThroughJson()
    {
        const QJsonObject json{{"machine"_L1, "laptop"_L1},
                               {"cpu"_L1, 0},
                               {"memory"_L1, 61},
                               {"taken_at"_L1, "2026-12-27T10:30:00.000Z"_L1}};
        const MachineLoad load = MachineLoad::fromJson(json);
        QCOMPARE(load.machine, u"laptop"_s);
        QCOMPARE(load.cpu, std::optional(0)); // nothing to do is not unknown
        QCOMPARE(load.memory, std::optional(61));
        QCOMPARE(load.toJson(), json);
    }

    // Only the percentages count of what is sent: whose they are and when is the collector's to
    // say.
    void takesTheTwoPercentages()
    {
        QString error;
        const auto load = MachineLoad::checked({{"cpu"_L1, 100},
                                                {"memory"_L1, 0},
                                                {"machine"_L1, "attic"_L1},
                                                {"taken_at"_L1, "2026-12-27T10:30:00.000Z"_L1},
                                                {"mood"_L1, "good"_L1}},
                                               error);
        QVERIFY2(load, qPrintable(error));
        QCOMPARE(*load, (MachineLoad{.cpu = 100, .memory = 0}));
        // One that could not be read is left out.
        const auto half = MachineLoad::checked({{"memory"_L1, 40}}, error);
        QVERIFY2(half, qPrintable(error));
        QCOMPARE(half->cpu, std::nullopt);
        QCOMPARE(half->toJson(), (QJsonObject{{"memory"_L1, 40}}));
    }

    void refusesAMistake_data()
    {
        QTest::addColumn<QJsonObject>("json");
        QTest::newRow("nothing") << QJsonObject();
        QTest::newRow("over 100") << QJsonObject{{"cpu"_L1, 101}, {"memory"_L1, 40}};
        QTest::newRow("below 0") << QJsonObject{{"cpu"_L1, 1}, {"memory"_L1, -1}};
        QTest::newRow("not whole") << QJsonObject{{"cpu"_L1, 1.5}};
        QTest::newRow("a text") << QJsonObject{{"cpu"_L1, "12"_L1}};
        QTest::newRow("null") << QJsonObject{{"cpu"_L1, QJsonValue()}, {"memory"_L1, 40}};
    }
    void refusesAMistake()
    {
        QFETCH(const QJsonObject, json);
        QString error;
        QVERIFY(!MachineLoad::checked(json, error));
        QVERIFY(!error.isEmpty());
    }

    void leavesOutWhatIsNoPercentage()
    {
        const MachineLoad load =
            MachineLoad::fromJson({{"machine"_L1, "laptop"_L1}, {"cpu"_L1, 250}});
        QCOMPARE(load.machine, u"laptop"_s);
        QCOMPARE(load.cpu, std::nullopt);
    }

    void getsOld()
    {
        const Time now = timeFromText(u"2026-12-27T10:30:00.000Z");
        MachineLoad load;
        load.takenAt = now - MachineLoad::kOld;
        QVERIFY(!load.isOldAt(now));
        QVERIFY(load.isOldAt(now + 1ms));
        load.takenAt = now + 1min; // another computer's clock
        QVERIFY(!load.isOldAt(now));
    }
};

QTEST_GUILESS_MAIN(MachineLoadTest)
#include "tst_machineload.moc"
