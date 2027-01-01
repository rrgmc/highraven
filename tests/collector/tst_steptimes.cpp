#include "TestBoard.h"
#include "collector/StepTimes.h"

#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

// Lists with one step each, which takes 1, 2, 3 … minutes.
std::vector<PastStep> oneStepEach(int count, qint64 before = 0)
{
    std::vector<PastStep> steps;
    for (int i = 1; i <= count; ++i)
        steps.push_back({kNoon, 1, before, i * 60, i * 60});
    return steps;
}

Event listing(Script &script, Time time, Task::Status step)
{
    Event event = script.tool(time);
    event.tasks = QList<Task>{{u"Build"_s, step, {}}};
    return event;
}

} // namespace

// How long a list may still take, by earlier ones (docs/collector.md, "When a list of tasks may
// end").
class StepTimesTest : public QObject
{
    Q_OBJECT

private slots:
    void needsEnoughSteps()
    {
        StepTimes times(1, 0);
        times.add(oneStepEach(14));
        QVERIFY(times.estimates().isEmpty());
        times.add(oneStepEach(1));
        QVERIFY(!times.estimates().isEmpty());
    }

    void goesByTheMiddleHalf()
    {
        StepTimes times(1, 0);
        times.add(oneStepEach(40));
        const QList<TasksEstimate> estimates = times.estimates();
        QCOMPARE(estimates.first(), (TasksEstimate{0, 11 * 60, 31 * 60}));
        // After 316 s only those of 6 minutes and more are left: 35 of them.
        const auto later = std::ranges::find(estimates, 316, &TasksEstimate::after);
        QVERIFY(later != estimates.end());
        QCOMPARE(*later, (TasksEstimate{316, 14 * 60 - 316, 32 * 60 - 316}));
        // Fewer than 15 are left at the next moment.
        QCOMPARE(estimates.last().after, 1214);
    }

    void prefersThoseAfterAsMuchWork()
    {
        StepTimes times(1, 3600);
        times.add(oneStepEach(40)); // right at the beginning of their lists
        QCOMPARE(times.estimates().first().most, 31 * 60);
        times.add(oneStepEach(20, 3000));
        QCOMPARE(times.estimates().first(), (TasksEstimate{0, 6 * 60, 16 * 60}));
    }

    void leavesOutOtherNumbersOfSteps()
    {
        StepTimes times(2, 0);
        times.add(oneStepEach(40));
        QVERIFY(times.estimates().isEmpty());
        // From six on they count as one.
        StepTimes many(9, 0);
        std::vector<PastStep> steps = oneStepEach(20);
        for (PastStep &step : steps)
            step.left = 6;
        many.add(steps);
        QVERIFY(!many.estimates().isEmpty());
    }

    void isWorkedOutOnceForEachStep()
    {
        TestBoard board;
        QList<Event> events;
        for (int i = 1; i <= 20; ++i) {
            Script script(u"past%1"_s.arg(i));
            events << script.turn(kNoon) << listing(script, kNoon, Task::Status::InProgress)
                   << listing(script, kNoon + i * 1min, Task::Status::Completed);
        }
        Script script(u"now"_s);
        board.setTime(kNoon + 1h);
        board->apply(events);
        board->apply({script.turn(kNoon + 1h),
                    listing(script, kNoon + 1h, Task::Status::InProgress)});
        const QList<TasksEstimate> estimates = board->session(script.key()).tasksEstimates;
        QCOMPARE(estimates.first(), (TasksEstimate{0, 6 * 60, 16 * 60}));
        // A list that ends meanwhile changes nothing, until the collector starts again.
        Script other(u"other"_s);
        board->apply({other.turn(kNoon), listing(other, kNoon, Task::Status::InProgress),
                    listing(other, kNoon + 50min, Task::Status::Completed)});
        QCOMPARE(board->session(script.key()).tasksEstimates, estimates);
        board.reopen();
        QVERIFY(!board->session(script.key()).tasksEstimates.isEmpty());
        // One that is over has none.
        board.setTime(kNoon + 61min);
        board->apply({listing(script, kNoon + 61min, Task::Status::Completed)});
        QVERIFY(board->session(script.key()).tasksEstimates.isEmpty());
    }
};

QTEST_GUILESS_MAIN(StepTimesTest)

#include "tst_steptimes.moc"
