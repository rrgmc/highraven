#include "forge/CheckSummary.h"

#include "protocol/Progress.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{

constexpr qsizetype kMaxFailing = 10;
// A check never takes exactly as long as the last time, so it is late only from here on.
constexpr auto kLateAfter = 1min;
constexpr seconds kMostLate = days(365); // more is a clock that is wrong

QString stateText(ForgeCheck::State state)
{
    switch (state) {
    case ForgeCheck::State::Passed:
        return u"passed"_s;
    case ForgeCheck::State::Failed:
        return u"failed"_s;
    case ForgeCheck::State::Running:
        return u"running"_s;
    case ForgeCheck::State::Queued:
        return u"queued"_s;
    case ForgeCheck::State::Skipped:
        break;
    }
    return u"skipped"_s;
}

// Nothing when it is not known, and below 0 for one that is late.
std::optional<int> secondsLeft(const ForgeCheck &check, const CheckDurations &durations, Time now)
{
    const auto known = durations.constFind(check.name);
    if (known == durations.constEnd() || !isSet(check.startedAt))
        return std::nullopt;
    const auto left = seconds(*known) - duration_cast<seconds>(now - check.startedAt);
    if (left <= -kLateAfter)
        return static_cast<int>(std::max<qint64>(left.count(), -kMostLate.count()));
    // No more than usual when the clocks differ.
    return static_cast<int>(std::max<qint64>(1, std::min<qint64>(left.count(), *known)));
}

// Those that count, in the order of a bar: what is done, then what runs, the oldest first, then
// what waits. The forge gives them in any order, and in another one each time.
QList<Checks::Job> jobsOf(QList<ForgeCheck> checks, const CheckDurations &durations)
{
    using State = ForgeCheck::State;
    checks.removeIf([](const ForgeCheck &check) { return check.state == State::Skipped; });
    std::ranges::stable_sort(checks, {}, [](const ForgeCheck &check) {
        const bool isRunning = check.state == State::Running;
        return std::tuple(check.state, isRunning ? check.startedAt : kNoTime, check.name);
    });
    QList<Checks::Job> jobs;
    for (const ForgeCheck &check : std::as_const(checks)) {
        Checks::Job job{.name = check.name, .state = stateText(check.state)};
        if (check.state == State::Running) {
            job.startedAt = check.startedAt;
            job.tookSeconds = durations.value(check.name);
            job.stepsDone = check.stepsDone;
            job.steps = check.steps;
            job.step = check.step;
        }
        jobs.append(job);
    }
    return jobs;
}

// Each with how many of its jobs are done. Nothing when one job names no stage, as on GitHub, when
// all are in one, or when they are too many as well.
QList<Checks::Job> stagesOf(const QList<ForgeCheck> &checks)
{
    using State = ForgeCheck::State;
    struct Stage {
        QString name;
        int failed = 0;
        int done = 0;
        int running = 0;
        int all = 0;
    };
    QList<Stage> stages;
    for (const ForgeCheck &check : checks) {
        if (check.state == State::Skipped)
            continue;
        if (check.stage.isEmpty())
            return {};
        auto stage = std::ranges::find(stages, check.stage, &Stage::name);
        if (stage == stages.end())
            stage = stages.insert(stages.end(), Stage{.name = check.stage});
        ++stage->all;
        stage->failed += check.state == State::Failed ? 1 : 0;
        stage->done += check.state == State::Failed || check.state == State::Passed ? 1 : 0;
        stage->running += check.state == State::Running ? 1 : 0;
    }
    if (stages.size() < 2 || stages.size() > kMostDrawnSteps)
        return {};
    QList<Checks::Job> jobs;
    for (const Stage &stage : std::as_const(stages)) {
        const bool goesOn = stage.done < stage.all;
        const State state = goesOn
                                ? (stage.done + stage.running > 0 ? State::Running : State::Queued)
                            : stage.failed > 0 ? State::Failed
                                               : State::Passed;
        Checks::Job job{.name = stage.name, .state = stateText(state)};
        if (state == State::Running) {
            job.stepsDone = stage.done;
            job.steps = stage.all;
        }
        jobs.append(job);
    }
    return jobs;
}

} // namespace

std::optional<Checks> summaryOf(const QList<ForgeCheck> &checks, const CheckDurations &durations,
                                Time now)
{
    if (checks.isEmpty())
        return std::nullopt;
    Checks summary;
    summary.total = static_cast<int>(checks.size());
    std::optional<int> left; // of the one that takes longest
    bool isLeftKnown = true;
    for (const ForgeCheck &check : checks) {
        switch (check.state) {
        case ForgeCheck::State::Passed:
            ++summary.passed;
            break;
        case ForgeCheck::State::Failed:
            ++summary.failed;
            summary.failing.append({check.name, check.url});
            break;
        case ForgeCheck::State::Running:
            ++summary.running;
            if (const auto own = secondsLeft(check, durations, now))
                left = std::max(left, own);
            else
                isLeftKnown = false;
            break;
        case ForgeCheck::State::Queued:
            ++summary.queued;
            break;
        case ForgeCheck::State::Skipped:
            ++summary.skipped;
            break;
        }
    }
    std::ranges::stable_sort(summary.failing, {}, &Checks::Failing::name);
    if (summary.failing.size() > kMaxFailing)
        summary.failing.resize(kMaxFailing);

    if (summary.running > 0)
        summary.state = u"running"_s;
    else if (summary.queued > 0)
        summary.state = u"queued"_s;
    else
        summary.state = summary.failed > 0 ? u"failed"_s : u"passed"_s;
    if (left && isLeftKnown) {
        if (*left > 0) {
            summary.etaSeconds = left;
        } else {
            summary.isOverdue = true;
            summary.overdueSeconds = -*left;
        }
    }
    if (summary.goOn() && summary.counted() <= kMostDrawnSteps)
        summary.jobs = jobsOf(checks, durations);
    else if (summary.goOn())
        summary.stages = stagesOf(checks);
    return summary;
}

CheckDurations durationsOf(const QList<ForgeCheck> &checks)
{
    CheckDurations durations;
    for (const ForgeCheck &check : checks) {
        if (check.state != ForgeCheck::State::Passed || !isSet(check.startedAt) ||
            check.completedAt < check.startedAt)
            continue;
        const auto taken = duration_cast<seconds>(check.completedAt - check.startedAt);
        if (taken < days(1))
            durations.insert(check.name, static_cast<int>(taken.count()));
    }
    return durations;
}

} // namespace highraven
