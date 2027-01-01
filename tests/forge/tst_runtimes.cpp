#include "forge/RunTimes.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using State = ForgeCheck::State;

const Time kNow = timeFromText(u"2026-12-18T12:00:00Z");

ForgeCheck passed(const QString &name, Time from, Time to)
{
    return {name, {}, State::Passed, from, to};
}

ForgeCheck running(const QString &name, Time from)
{
    return {name, {}, State::Running, from, {}};
}

ForgeCheck of(const QString &name, State state)
{
    return {name, {}, state, {}, {}};
}

// "changes" takes a minute, then "test" 10 and "lint" 2, then "publish" 5, each after 10 s.
QList<ForgeCheck> wholeRun(Time begun, std::chrono::minutes test = 10min)
{
    const Time tested = begun + 70s + test;
    return {passed(u"changes"_s, begun, begun + 1min),
            passed(u"test"_s, begun + 70s, tested),
            passed(u"lint"_s, begun + 70s, begun + 190s),
            passed(u"publish"_s, tested + 10s, tested + 310s),
            of(u"windows"_s, State::Skipped)};
}

const QList<PastRun> kRuns{*pastRunOf(wholeRun(kNow - 24h))};

} // namespace

// How long a run still takes, by earlier ones (docs/collector.md, "The time left of a run").
class RunTimesTest : public QObject
{
    Q_OBJECT

private slots:
    void keepsARunThatPassed()
    {
        const PastRun run = kRuns.first();
        QCOMPARE(run.endedAt, kNow - 24h + 980s);
        const QList<PastRun::Job> jobs{{u"changes"_s, 0, 60},
                                       {u"lint"_s, 70, 190},
                                       {u"test"_s, 70, 670},
                                       {u"publish"_s, 680, 980}};
        QCOMPARE(run.jobs, jobs);
        QCOMPARE(run.skipped, QStringList{u"windows"_s});
        PastRun read = PastRun::fromJson(run.toJson());
        read.endedAt = run.endedAt; // a column of its own
        QCOMPARE(read, run);
    }

    void keepsNoOther()
    {
        QVERIFY(!pastRunOf({}));
        for (const State state : {State::Running, State::Queued, State::Failed})
            QVERIFY(!pastRunOf(wholeRun(kNow) << of(u"more"_s, state)));
        // No job says when it ran.
        QVERIFY(!pastRunOf({of(u"lint"_s, State::Passed)}));
        // Somebody started a part of it again, an hour later.
        QVERIFY(!pastRunOf(wholeRun(kNow) << passed(u"again"_s, kNow + 1h, kNow + 61min)));
        QVERIFY(pastRunOf(wholeRun(kNow) << passed(u"again"_s, kNow + 20min, kNow + 25min)));
    }

    void countsTheJobsThatAreStillToCome()
    {
        // GitHub shows only "changes", 20 s after it began: all but that is left.
        QCOMPARE(secondsToEnd({running(u"changes"_s, kNow - 20s)}, kRuns, {}, kNow), 960);
        // "lint" is over, and "test" has run for 4 minutes: 6 more, the wait and "publish".
        QList<ForgeCheck> checks{passed(u"changes"_s, kNow - 310s, kNow - 250s),
                                 passed(u"lint"_s, kNow - 240s, kNow - 150s),
                                 running(u"test"_s, kNow - 240s),
                                 of(u"windows"_s, State::Skipped)};
        QCOMPARE(secondsToEnd(checks, kRuns, {}, kNow), 360 + 10 + 300);
        // Only the last one is left, and waits for a computer.
        checks = {passed(u"changes"_s, kNow - 800s, kNow - 740s),
                  passed(u"test"_s, kNow - 700s, kNow - 20s), of(u"publish"_s, State::Queued)};
        QCOMPARE(secondsToEnd(checks, kRuns, {}, kNow), 300);
        // Nothing goes on.
        QVERIFY(!secondsToEnd({checks.at(0), checks.at(1)}, kRuns, {}, kNow));
    }

    void isLateOnceTheWholeRunIs()
    {
        const auto testFor = [](std::chrono::seconds time) {
            return QList<ForgeCheck>{passed(u"changes"_s, kNow - time - 70s, kNow - time - 10s),
                                     running(u"test"_s, kNow - time)};
        };
        // "test" takes longer than usual, and "publish" still follows.
        QCOMPARE(secondsToEnd(testFor(10min), kRuns, {}, kNow), 311);
        QCOMPARE(secondsToEnd(testFor(14min), kRuns, {}, kNow), 311);
        // By now all of it should be over, for 2 minutes.
        QCOMPARE(secondsToEnd(testFor(910s + 2min), kRuns, {}, kNow), -120);
        // That one was never seen before, so nobody knows whether it is late.
        QVERIFY(!secondsToEnd(testFor(910s + 2min) << running(u"new"_s, kNow - 1min), kRuns, {},
                              kNow));
        QCOMPARE(secondsToEnd(testFor(10min) << running(u"new"_s, kNow - 1min), kRuns, {}, kNow),
                 311);
    }

    void isNotLateForOneThatWaits()
    {
        // Somebody started "publish" again, a day after the rest. Then the whole run.
        QList<ForgeCheck> checks = wholeRun(kNow - 24h);
        checks[3] = of(u"publish"_s, State::Queued);
        QCOMPARE(secondsToEnd(checks, kRuns, {}, kNow), 300);
        checks[0] = of(u"changes"_s, State::Queued);
        QCOMPARE(secondsToEnd(checks, kRuns, {}, kNow), 300);
        // GitLab lists those that wait for a job that runs, which can be late.
        checks = {passed(u"changes"_s, kNow - 1100s, kNow - 1040s),
                  running(u"test"_s, kNow - 1030s), of(u"publish"_s, State::Queued)};
        QCOMPARE(secondsToEnd(checks, kRuns, {}, kNow), -120);
    }

    void goesByThoseThatAreMostAlike()
    {
        QList<PastRun> runs;
        for (const auto test : {40min, 12min, 10min, 30min})
            runs << *pastRunOf(wholeRun(kNow - (5 + runs.size()) * 24h, test));
        // Newer, but of another workflow.
        for (int i = 1; i < 4; ++i)
            runs << *pastRunOf({passed(u"site"_s, kNow - i * 24h, kNow - i * 24h + 1min)});
        const QList<ForgeCheck> checks{passed(u"changes"_s, kNow - 70s, kNow - 10s),
                                       running(u"test"_s, kNow)};
        // The middle of the newest three, 40, 12 and 10 minutes.
        QCOMPARE(secondsToEnd(checks, runs, {}, kNow), 12 * 60 + 310);
        // The newest one is not like one that skips "windows".
        QList<ForgeCheck> other = wholeRun(kNow - 24h, 11min);
        other.last() = passed(u"windows"_s, kNow - 24h + 70s, kNow - 23h);
        runs << *pastRunOf(other);
        const ForgeCheck skipped = of(u"windows"_s, State::Skipped);
        QCOMPARE(secondsToEnd(checks + QList{skipped}, runs, {}, kNow), 12 * 60 + 310);
    }

    void doesWithoutEarlierRuns()
    {
        const CheckDurations durations{{u"test"_s, 300}, {u"deploy"_s, 400}};
        const QList<ForgeCheck> checks{running(u"test"_s, kNow - 1min)};
        QCOMPARE(secondsToEnd(checks, {}, durations, kNow), 240);
        QCOMPARE(secondsToEnd(checks + QList{of(u"deploy"_s, State::Queued)}, {}, durations, kNow),
                 400);
        QVERIFY(!secondsToEnd(checks, {}, {}, kNow));
        // No more than usual when the clocks differ.
        QCOMPARE(secondsToEnd(checks, {}, durations, kNow - 10min), 300);
    }
};

QTEST_GUILESS_MAIN(RunTimesTest)

#include "tst_runtimes.moc"
