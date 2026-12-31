#include "forge/CheckSummary.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using State = ForgeCheck::State;

const Time kNow = timeFromText(u"2026-12-18T12:00:00Z");

const QList<ForgeCheck> kChecks{
    {u"lint"_s, {}, State::Passed, kNow - 5min, kNow - 4min},
    {u"test (windows)"_s, u"https://ci.example/1"_s, State::Failed, {}, {}},
    {u"test (linux)"_s, {}, State::Running, kNow - 2min, {}},
    {u"build"_s, {}, State::Running, kNow - 1min, {}},
    {u"deploy"_s, {}, State::Queued, {}, {}},
    {u"docs"_s, {}, State::Skipped, {}, {}},
};

} // namespace

class CheckSummaryTest : public QObject
{
    Q_OBJECT

private slots:
    void countsThem();
    void knowsTheTimeLeftOnlyWhenAllDo();
    void saysWhenTheyAreOverdue();
    void saysOneStateForAll_data();
    void saysOneStateForAll();
    void listsTenFailingOnes();
    void learnsFromThosePassed();
};

void CheckSummaryTest::countsThem()
{
    const auto summary = summaryOf(kChecks, {{u"test (linux)"_s, 300}, {u"build"_s, 120}}, kNow);
    QVERIFY(summary);
    const QJsonObject failing{{"name"_L1, "test (windows)"_L1},
                              {"url"_L1, "https://ci.example/1"_L1}};
    const QJsonObject expected{
        {"state"_L1, "running"_L1}, {"total"_L1, 6},         {"passed"_L1, 1},
        {"failed"_L1, 1},           {"running"_L1, 2},       {"queued"_L1, 1},
        {"skipped"_L1, 1},          {"eta_seconds"_L1, 180}, {"failing"_L1, QJsonArray{failing}}};
    QCOMPARE(summary->toJson(), expected);
    QVERIFY(!summaryOf({}, {}, kNow));
}

void CheckSummaryTest::knowsTheTimeLeftOnlyWhenAllDo()
{
    QVERIFY(!summaryOf(kChecks, {{u"build"_s, 120}}, kNow)->etaSeconds);
    const QList<ForgeCheck> one{kChecks.at(2)};
    QCOMPARE(summaryOf(one, {{u"test (linux)"_s, 60}}, kNow - 10min)->etaSeconds, 60);
    ForgeCheck noStart = kChecks.at(2);
    noStart.startedAt = kNoTime;
    const auto unknown = summaryOf({noStart}, {{u"test (linux)"_s, 60}}, kNow);
    QVERIFY(!unknown->etaSeconds && !unknown->isOverdue);
}

void CheckSummaryTest::saysWhenTheyAreOverdue()
{
    // "test (linux)" has run for 2 minutes, and "build" for one.
    const QList<ForgeCheck> one{kChecks.at(2)};
    const auto late = summaryOf(one, {{u"test (linux)"_s, 60}}, kNow);
    QVERIFY(late->isOverdue && !late->etaSeconds);
    // Not for a little more than the last time.
    const auto almost = summaryOf(one, {{u"test (linux)"_s, 61}}, kNow);
    QVERIFY(!almost->isOverdue);
    QCOMPARE(almost->etaSeconds, 1);
    // While another one has time left, that is how long they take.
    const auto other = summaryOf(kChecks, {{u"test (linux)"_s, 60}, {u"build"_s, 120}}, kNow);
    QVERIFY(!other->isOverdue);
    QCOMPARE(other->etaSeconds, 60);
    // Nobody knows how long one takes that never passed.
    const auto unknown = summaryOf(kChecks, {{u"test (linux)"_s, 60}}, kNow);
    QVERIFY(!unknown->isOverdue && !unknown->etaSeconds);
}

void CheckSummaryTest::saysOneStateForAll_data()
{
    QTest::addColumn<QList<int>>("which");
    QTest::addColumn<QString>("state");
    QTest::newRow("passed") << QList<int>{0} << u"passed"_s;
    QTest::newRow("one failed") << QList<int>{0, 1} << u"failed"_s;
    QTest::newRow("failed, and one runs") << QList<int>{1, 2} << u"running"_s;
    QTest::newRow("one runs, one waits") << QList<int>{2, 4} << u"running"_s;
    QTest::newRow("failed, and one waits") << QList<int>{1, 4} << u"queued"_s;
    QTest::newRow("all skipped") << QList<int>{5} << u"passed"_s;
}

void CheckSummaryTest::saysOneStateForAll()
{
    QFETCH(const QList<int>, which);
    QList<ForgeCheck> checks;
    for (const int i : which)
        checks.append(kChecks.at(i));
    QTEST(summaryOf(checks, {}, kNow)->state, "state");
}

void CheckSummaryTest::listsTenFailingOnes()
{
    QList<ForgeCheck> checks;
    for (int i = 25; i >= 10; --i)
        checks.append({QString::number(i), {}, State::Failed, {}, {}});
    const auto summary = summaryOf(checks, {}, kNow);
    QCOMPARE(summary->failed, 16);
    QCOMPARE(summary->failing.size(), 10);
    QCOMPARE(summary->failing.first().name, u"10"_s);
}

void CheckSummaryTest::learnsFromThosePassed()
{
    QList<ForgeCheck> checks = kChecks;
    checks.append({u"no end"_s, {}, State::Passed, kNow - 1min, {}});
    checks.append({u"no start"_s, {}, State::Passed, {}, kNow});
    checks.append({u"backwards"_s, {}, State::Passed, kNow, kNow - 1min});
    checks.append({u"absurd"_s, {}, State::Passed, kNow - std::chrono::years(50), kNow});
    QCOMPARE(durationsOf(checks), (CheckDurations{{u"lint"_s, 60}}));
}

QTEST_GUILESS_MAIN(CheckSummaryTest)
#include "tst_checksummary.moc"
