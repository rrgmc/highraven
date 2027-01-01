#include "collector/StepTimes.h"

#include <algorithm>
#include <array>

namespace highraven
{

namespace
{

// More steps than these count as so many: few lists have more.
constexpr int kMostLeft = 6;
// Work of about the same length is between two of these.
constexpr std::array<qint64, 5> kWorkLimits{170, 480, 1358, 3840, 10861};
// A new estimate for each of these moments of a step. The longer it lasts, the longer it is likely
// to go on, so they are close together at first. One estimate for the whole step runs out early.
constexpr std::array<qint64, 19> kMoments{0,   30,  42,   58,   82,   115,  161,  226,  316, 442,
                                          619, 867, 1214, 1700, 2380, 3333, 4666, 6533, 9147};
// Fewer say nothing.
constexpr size_t kFewestSteps = 15;

int leftGroup(int left)
{
    return std::min(left, kMostLeft);
}

int workGroup(qint64 before)
{
    return static_cast<int>(std::ranges::upper_bound(kWorkLimits, before) - kWorkLimits.begin());
}

} // namespace

StepTimes::StepTimes(int left, qint64 before)
    : m_left(leftGroup(left)),
      m_before(workGroup(before))
{
}

void StepTimes::add(const std::vector<PastStep> &steps)
{
    for (const PastStep &step : steps) {
        if (leftGroup(step.left) != m_left)
            continue;
        m_sameLeft.emplace_back(step.lasted, step.toEnd);
        if (workGroup(step.before) == m_before)
            m_alike.emplace_back(step.lasted, step.toEnd);
    }
}

// The middle half of them: a quarter ended sooner, and a quarter later.
TasksEstimate StepTimes::estimateOf(std::vector<qint64> toEnd, qint64 after)
{
    std::ranges::sort(toEnd);
    return {after, toEnd.at(toEnd.size() / 4) - after, toEnd.at(toEnd.size() * 3 / 4) - after};
}

QList<TasksEstimate> StepTimes::estimates() const
{
    QList<TasksEstimate> estimates;
    for (const qint64 after : kMoments) {
        std::vector<qint64> toEnd;
        for (const auto *steps : {&m_alike, &m_sameLeft}) {
            toEnd.clear();
            for (const auto &[lasted, whole] : *steps) {
                if (after == 0 || lasted > after)
                    toEnd.push_back(whole);
            }
            if (toEnd.size() >= kFewestSteps)
                break;
        }
        if (toEnd.size() < kFewestSteps)
            break;
        estimates.append(estimateOf(std::move(toEnd), after));
    }
    return estimates;
}

} // namespace highraven
