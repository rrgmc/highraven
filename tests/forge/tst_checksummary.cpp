#include "forge/CheckSummary.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include <algorithm>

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
    void leavesOutThoseThatItDoesNotKnow();
    void saysWhenTheyAreOverdue();
    void saysOneStateForAll_data();
    void saysOneStateForAll();
    void listsTenFailingOnes();
    void learnsFromThosePassed();
    void namesTheJobsThatGoOn();
    void namesTheStagesOfMany();
};

void CheckSummaryTest::countsThem()
{
    const auto summary =
        summaryOf(kChecks, {}, {{u"test (linux)"_s, 300}, {u"build"_s, 120}}, kNow);
    QVERIFY(summary);
    const QJsonObject failing{{"name"_L1, "test (windows)"_L1},
                              {"url"_L1, "https://ci.example/1"_L1}};
    const QJsonObject expected{
        {"state"_L1, "running"_L1}, {"total"_L1, 6},         {"passed"_L1, 1},
        {"failed"_L1, 1},           {"running"_L1, 2},       {"queued"_L1, 1},
        {"skipped"_L1, 1},          {"eta_seconds"_L1, 180}, {"failing"_L1, QJsonArray{failing}}};
    QJsonObject counts = summary->toJson();
    counts.remove("jobs"_L1);
    QCOMPARE(counts, expected);
    QVERIFY(!summaryOf({}, {}, {}, kNow));
}

void CheckSummaryTest::leavesOutThoseThatItDoesNotKnow()
{
    // So it is the least that they take.
    QCOMPARE(summaryOf(kChecks, {}, {{u"build"_s, 120}}, kNow)->etaSeconds, 60);
    const QList<ForgeCheck> one{kChecks.at(2)};
    QCOMPARE(summaryOf(one, {}, {{u"test (linux)"_s, 60}}, kNow - 10min)->etaSeconds, 60);
    ForgeCheck noStart = kChecks.at(2);
    noStart.startedAt = kNoTime;
    const auto unknown = summaryOf({noStart}, {}, {{u"test (linux)"_s, 60}}, kNow);
    QVERIFY(!unknown->etaSeconds && !unknown->isOverdue);
}

void CheckSummaryTest::saysWhenTheyAreOverdue()
{
    // "test (linux)" has run for 2 minutes, and "build" for one.
    const QList<ForgeCheck> one{kChecks.at(2)};
    const auto late = summaryOf(one, {}, {{u"test (linux)"_s, 60}}, kNow);
    QVERIFY(late->isOverdue && !late->etaSeconds);
    QCOMPARE(late->overdueSeconds, 60);
    // Not for a little more than the last time.
    const auto almost = summaryOf(one, {}, {{u"test (linux)"_s, 61}}, kNow);
    QVERIFY(!almost->isOverdue && almost->overdueSeconds == 0);
    QCOMPARE(almost->etaSeconds, 1);
    // Of several, the one that is late by the least is likely to end last.
    const auto both =
        summaryOf(kChecks, {}, {{u"test (linux)"_s, 60}, {u"build"_s, 60}}, kNow + 2min);
    QCOMPARE(both->overdueSeconds, 120);
    // While another one has time left, that is how long they take.
    const auto other = summaryOf(kChecks, {}, {{u"test (linux)"_s, 60}, {u"build"_s, 120}}, kNow);
    QVERIFY(!other->isOverdue);
    QCOMPARE(other->etaSeconds, 60);
    // Nobody knows how long one takes that never passed.
    const auto unknown = summaryOf(kChecks, {}, {{u"test (linux)"_s, 60}}, kNow);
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
    QTEST(summaryOf(checks, {}, {}, kNow)->state, "state");
}

void CheckSummaryTest::listsTenFailingOnes()
{
    QList<ForgeCheck> checks;
    for (int i = 25; i >= 10; --i)
        checks.append({QString::number(i), {}, State::Failed, {}, {}});
    const auto summary = summaryOf(checks, {}, {}, kNow);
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

void CheckSummaryTest::namesTheJobsThatGoOn()
{
    QList<ForgeCheck> checks = kChecks;
    checks[3].steps = 20;
    checks[3].stepsDone = 11;
    checks[3].step = u"Test"_s;
    std::ranges::reverse(checks); // the forge gives them in any order
    const auto summary = summaryOf(checks, {}, {{u"test (linux)"_s, 300}, {u"lint"_s, 60}}, kNow);
    // Without the skipped one, and with the oldest of those that run first.
    const QList<Checks::Job> expected{
        {.name = u"lint"_s, .state = u"passed"_s},
        {.name = u"test (windows)"_s, .state = u"failed"_s},
        {.name = u"test (linux)"_s,
         .state = u"running"_s,
         .startedAt = kNow - 2min,
         .tookSeconds = 300},
        {.name = u"build"_s,
         .state = u"running"_s,
         .startedAt = kNow - 1min,
         .stepsDone = 11,
         .steps = 20,
         .step = u"Test"_s},
        {.name = u"deploy"_s, .state = u"queued"_s},
    };
    QCOMPARE(summary->jobs, expected);
    QVERIFY(summary->stages.isEmpty());
    // Nothing goes on.
    QVERIFY(summaryOf({kChecks.at(0), kChecks.at(1)}, {}, {}, kNow)->jobs.isEmpty());
}

void CheckSummaryTest::namesTheStagesOfMany()
{
    const auto add = [](QList<ForgeCheck> &to, const QString &stage, State state, int count) {
        for (int i = 0; i < count; ++i) {
            to.append({.name = u"%1 %2"_s.arg(stage).arg(to.size()),
                       .url = {},
                       .state = state,
                       .stage = stage});
        }
    };
    QList<ForgeCheck> checks;
    add(checks, u"build"_s, State::Passed, 3);
    add(checks, u"lint"_s, State::Passed, 1);
    add(checks, u"lint"_s, State::Failed, 1);
    add(checks, u"test"_s, State::Failed, 1);
    add(checks, u"test"_s, State::Passed, 1);
    add(checks, u"test"_s, State::Skipped, 2);
    add(checks, u"test"_s, State::Queued, 4);
    add(checks, u"deploy"_s, State::Queued, 2);
    QCOMPARE(checks.size(), 15); // of which 13 count
    const auto summary = summaryOf(checks, {}, {}, kNow);
    const QList<Checks::Job> expected{
        {.name = u"build"_s, .state = u"passed"_s},
        {.name = u"lint"_s, .state = u"failed"_s},
        {.name = u"test"_s, .state = u"running"_s, .stepsDone = 2, .steps = 6},
        {.name = u"deploy"_s, .state = u"queued"_s},
    };
    QCOMPARE(summary->stages, expected);
    QVERIFY(summary->jobs.isEmpty());

    // GitHub has no stages.
    checks[0].stage.clear();
    QVERIFY(summaryOf(checks, {}, {}, kNow)->stages.isEmpty());
    // One stage says no more than the count, and too many are too thin.
    QList<ForgeCheck> one;
    add(one, u"test"_s, State::Queued, 13);
    QVERIFY(summaryOf(one, {}, {}, kNow)->stages.isEmpty());
    QList<ForgeCheck> many;
    for (int i = 0; i < 13; ++i)
        add(many, u"stage %1"_s.arg(i), State::Queued, 1);
    QVERIFY(summaryOf(many, {}, {}, kNow)->stages.isEmpty());
}

QTEST_GUILESS_MAIN(CheckSummaryTest)
#include "tst_checksummary.moc"
