#pragma once

#include "protocol/Session.h"
#include "protocol/Time.h"

#include <QList>

#include <utility>
#include <vector>

namespace highraven
{

// How long a list of tasks may still take, by the lists that are over (docs/collector.md, "When a
// list of tasks may end"). The times are working time, in seconds.

// A step of a list that is over, from when it became the next one to when it was done.
struct PastStep {
    Time listEndedAt{};
    int left = 0;      // steps to do when it began, itself included
    qint64 before = 0; // what the steps before it took
    qint64 lasted = 0;
    qint64 toEnd = 0; // from its beginning to the end of its list
};

// Those to go by for a list with so many steps left, after the work that it took until then.
class StepTimes
{
public:
    StepTimes(int left, qint64 before);

    void add(const std::vector<PastStep> &steps);
    // Empty when there are too few to go by.
    QList<TasksEstimate> estimates() const;

private:
    using Step = std::pair<qint64, qint64>; // how long it lasted, and how long it was to the end

    static TasksEstimate estimateOf(std::vector<qint64> toEnd, qint64 after);

    int m_left;
    int m_before;
    std::vector<Step> m_alike;    // with as many steps left, after about as much work
    std::vector<Step> m_sameLeft; // after any
};

} // namespace highraven
