#include "forge/CheckSummary.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{

constexpr qsizetype kMaxFailing = 10;

// Nothing when it is not known.
std::optional<int> secondsLeft(const ForgeCheck &check, const CheckDurations &durations, Time now)
{
    const auto known = durations.constFind(check.name);
    if (known == durations.constEnd() || !isSet(check.startedAt))
        return std::nullopt;
    const auto left = seconds(*known) - duration_cast<seconds>(now - check.startedAt);
    // Nobody knows when one ends that takes longer than usual.
    if (left <= 0s)
        return std::nullopt;
    // No more than usual when the clocks differ.
    return static_cast<int>(std::min<qint64>(left.count(), *known));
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
    if (summary.running > 0 && isLeftKnown)
        summary.etaSeconds = left;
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
