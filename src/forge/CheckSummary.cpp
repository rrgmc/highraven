#include "forge/CheckSummary.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{

constexpr qsizetype kMaxFailing = 10;
// A check never takes exactly as long as the last time, so it is late only from here on.
constexpr auto kLateAfter = 1min;

// Nothing when it is not known, and 0 for one that is late.
std::optional<int> secondsLeft(const ForgeCheck &check, const CheckDurations &durations, Time now)
{
    const auto known = durations.constFind(check.name);
    if (known == durations.constEnd() || !isSet(check.startedAt))
        return std::nullopt;
    const auto left = seconds(*known) - duration_cast<seconds>(now - check.startedAt);
    if (left <= -kLateAfter)
        return 0;
    // No more than usual when the clocks differ.
    return static_cast<int>(std::max<qint64>(1, std::min<qint64>(left.count(), *known)));
}

} // namespace

std::optional<Checks> summaryOf(const QList<ForgeCheck> &checks, const CheckDurations &durations,
                                Time now)
{
    if (checks.isEmpty())
        return std::nullopt;
    Checks summary;
    summary.total = static_cast<int>(checks.size());
    int left = 0;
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
                left = std::max(left, *own);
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
    if (summary.running > 0 && isLeftKnown) {
        if (left > 0)
            summary.etaSeconds = left;
        else
            summary.isOverdue = true;
    }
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
