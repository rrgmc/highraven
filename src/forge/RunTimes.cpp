#include "forge/RunTimes.h"

#include <QJsonArray>

#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{

using State = ForgeCheck::State;

// A check never takes exactly as long as the last time, so it is late only from here on.
constexpr qint64 kLateAfter = 60;
constexpr qint64 kMostSeconds = 365 * 24 * 3600; // more is a clock that is wrong
// A job starts within this time of the one that it waits for, also when it waits for a computer.
constexpr qint64 kLongestBreak = 10 * 60;
// One alone can have been an odd one, and older ones had other jobs.
constexpr size_t kMostAlike = 3;

bool isOver(const ForgeCheck &check)
{
    return check.state != State::Running && check.state != State::Queued;
}

bool ranFor(const ForgeCheck &check)
{
    return isSet(check.startedAt) && check.completedAt >= check.startedAt;
}

bool hasJob(const PastRun &run, const QString &name)
{
    return std::ranges::find(run.jobs, name, &PastRun::Job::name) != run.jobs.end();
}

// By their name. Of two with the same one, such as of a tag and of a branch, that which goes on.
using ByName = QHash<QString, const ForgeCheck *>;

ByName byName(const QList<ForgeCheck> &checks)
{
    ByName named;
    for (const ForgeCheck &check : checks) {
        const auto known = named.constFind(check.name);
        if (known == named.constEnd() || isOver(**known))
            named.insert(check.name, &check);
    }
    return named;
}

// The newest of those that have the most of these checks. None that lacks over half of them.
std::vector<const PastRun *> mostAlike(const ByName &checks, const QList<PastRun> &runs)
{
    std::vector<std::pair<qsizetype, const PastRun *>> alike;
    for (const PastRun &run : runs) {
        const qsizetype missing = std::ranges::count_if(checks, [&run](const ForgeCheck *check) {
            return check->state == State::Skipped
                       ? !std::ranges::binary_search(run.skipped, check->name)
                       : !hasJob(run, check->name);
        });
        if (missing * 2 <= checks.size())
            alike.emplace_back(missing, &run);
    }
    std::ranges::stable_sort(alike, [](const auto &one, const auto &other) {
        return one.first != other.first ? one.first < other.first
                                        : one.second->endedAt > other.second->endedAt;
    });
    std::vector<const PastRun *> first;
    for (const auto &[missing, run] : alike) {
        if (first.size() == kMostAlike)
            break;
        first.push_back(run);
    }
    return first;
}

// In seconds from now on.
struct End {
    qint64 planned = 0;  // had each job taken as long as then
    qint64 expected = 0; // as it is now: what runs is not over yet
};

// Goes through the earlier run from where this one is. Each job begins as long after the one that
// it waited for as it did then. That one is taken to be the last that ended before it began.
std::optional<End> endLike(const PastRun &run, const ByName &checks,
                           const CheckDurations &durations, Time now)
{
    const auto fromNow = [now](Time time) -> qint64 {
        return duration_cast<seconds>(time - now).count();
    };
    qint64 begun = 0;
    for (const ForgeCheck *check : checks) {
        if (isSet(check->startedAt))
            begun = std::min(begun, std::max(fromNow(check->startedAt), -kMostSeconds));
    }
    std::optional<End> furthest;
    const auto goesOnUntil = [&furthest](const End &end) {
        furthest = furthest ? End{std::max(furthest->planned, end.planned),
                                  std::max(furthest->expected, end.expected)}
                            : end;
    };
    const auto endOfRunning = [&](const ForgeCheck &check, qint64 took) {
        // No more than usual when the clocks differ.
        const qint64 planned = std::min(fromNow(check.startedAt) + took, took);
        return End{planned, std::max<qint64>(1, planned)};
    };

    std::vector<End> ends;
    for (const PastRun::Job &job : run.jobs) {
        const qint64 took = job.end - job.begin;
        const ForgeCheck *check = checks.value(job.name);
        if (check && isOver(*check)) {
            const qint64 ended = isSet(check->completedAt) ? fromNow(check->completedAt) : 0;
            ends.push_back({ended, std::min<qint64>(0, ended)});
            continue;
        }
        if (check && check->state == State::Running && isSet(check->startedAt)) {
            ends.push_back(endOfRunning(*check, took));
            goesOnUntil(ends.back());
            continue;
        }
        qsizetype before = -1;
        for (qsizetype i = 0; i < qsizetype(ends.size()); ++i) {
            if (run.jobs.at(i).end <= job.begin + 1 && // the times are cut to seconds
                (before < 0 || run.jobs.at(i).end > run.jobs.at(before).end))
                before = i;
        }
        End begin{begun + job.begin, begun + job.begin};
        if (before >= 0) {
            const qint64 wait = job.begin - run.jobs.at(before).end;
            begin = {ends.at(size_t(before)).planned + wait,
                     ends.at(size_t(before)).expected + wait};
        }
        // One that only waits for a computer is not late, nor is one that was started again days
        // after those before it.
        if (check && check->state == State::Queued) {
            const ForgeCheck *previous =
                before >= 0 ? checks.value(run.jobs.at(before).name) : nullptr;
            if (before < 0 || (previous && isOver(*previous)))
                begin.planned = std::max<qint64>(0, begin.planned);
        }
        ends.push_back({begin.planned + took, std::max<qint64>(0, begin.expected) + took});
        goesOnUntil(ends.back());
    }

    // Those that the earlier run had not.
    for (const ForgeCheck *check : checks) {
        const auto took = durations.constFind(check->name);
        if (isOver(*check) || took == durations.constEnd() || hasJob(run, check->name))
            continue;
        if (check->state == State::Queued)
            goesOnUntil({*took, *took});
        else if (isSet(check->startedAt))
            goesOnUntil(endOfRunning(*check, *took));
    }
    return furthest;
}

qint64 middleOf(std::vector<qint64> numbers)
{
    std::ranges::sort(numbers);
    const size_t half = numbers.size() / 2;
    return numbers.size() % 2 == 1 ? numbers.at(half)
                                   : (numbers.at(half - 1) + numbers.at(half)) / 2;
}

} // namespace

QJsonObject PastRun::toJson() const
{
    QJsonArray all;
    for (const Job &job : jobs)
        all.append(QJsonArray{job.name, job.begin, job.end});
    return {{"jobs"_L1, all}, {"skipped"_L1, QJsonArray::fromStringList(skipped)}};
}

PastRun PastRun::fromJson(const QJsonObject &json)
{
    PastRun run;
    const QJsonArray jobs = json.value("jobs"_L1).toArray();
    for (const auto &job : jobs)
        run.jobs.append({job[0].toString(), job[1].toInteger(), job[2].toInteger()});
    const QJsonArray skipped = json.value("skipped"_L1).toArray();
    for (const auto &name : skipped)
        run.skipped.append(name.toString());
    return run;
}

std::optional<PastRun> pastRunOf(const QList<ForgeCheck> &checks)
{
    PastRun run;
    Time begun{};
    for (const ForgeCheck &check : checks) {
        if (!isOver(check) || check.state == State::Failed)
            return std::nullopt;
        if (check.state == State::Skipped) {
            run.skipped.append(check.name);
        } else if (ranFor(check)) {
            begun = isSet(begun) ? std::min(begun, check.startedAt) : check.startedAt;
            run.endedAt = std::max(run.endedAt, check.completedAt);
        }
    }
    if (!isSet(begun) || run.endedAt - begun >= days(1))
        return std::nullopt;
    for (const ForgeCheck &check : checks) {
        if (check.state == State::Passed && ranFor(check)) {
            run.jobs.append({check.name, duration_cast<seconds>(check.startedAt - begun).count(),
                             duration_cast<seconds>(check.completedAt - begun).count()});
        }
    }
    std::ranges::sort(run.jobs, {}, [](const PastRun::Job &job) {
        return std::tuple(job.begin, job.end, job.name);
    });
    run.skipped.sort();
    qint64 end = 0;
    for (const PastRun::Job &job : std::as_const(run.jobs)) {
        if (job.begin - end > kLongestBreak)
            return std::nullopt;
        end = std::max(end, job.end);
    }
    return run;
}

std::optional<int> secondsToEnd(const QList<ForgeCheck> &checks, const QList<PastRun> &runs,
                                const CheckDurations &durations, Time now)
{
    if (std::ranges::all_of(checks, isOver))
        return std::nullopt;
    const ByName named = byName(checks);
    std::vector<const PastRun *> alike = mostAlike(named, runs);
    const PastRun none;
    if (alike.empty())
        alike.push_back(&none);
    std::vector<qint64> planned;
    std::vector<qint64> expected;
    for (const PastRun *run : alike) {
        if (const auto end = endLike(*run, named, durations, now)) {
            planned.push_back(end->planned);
            expected.push_back(end->expected);
        }
    }
    if (planned.empty())
        return std::nullopt;

    const qint64 late = -middleOf(std::move(planned));
    // That all it knows of should be over says nothing of one that it does not know.
    const bool isAllKnown = std::ranges::all_of(named, [&](const ForgeCheck *check) {
        return check->state != State::Running ||
               (isSet(check->startedAt) &&
                (durations.contains(check->name) ||
                 std::ranges::any_of(alike, [check](const PastRun *run) {
                     return hasJob(*run, check->name);
                 })));
    });
    if (late >= 0 && !isAllKnown)
        return std::nullopt;
    if (late >= kLateAfter)
        return static_cast<int>(-std::min(late, kMostSeconds));
    return static_cast<int>(std::clamp<qint64>(middleOf(std::move(expected)), 1, kMostSeconds));
}

} // namespace highraven
