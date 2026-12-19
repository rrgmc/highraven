#pragma once

#include <chrono>
#include <optional>
#include <vector>

namespace highraven
{

// Which collector's notices count (docs/design.md, "Finding and preferring"): the highest-ranked
// one that answers. When it stops answering the next one takes over at once, and a better one only
// once it has answered steadily for a minute, so that one that comes and goes does not move us back
// and forth. Decides from what it is told, with the time passed in.
class FollowedCollector
{
public:
    using Time = std::chrono::steady_clock::time_point;

    static constexpr std::chrono::seconds kSteady{60};
    // With none to follow, the best has this long to answer before a lesser one is taken.
    static constexpr std::chrono::seconds kGrace{5};

    // `count` collectors, the best first.
    FollowedCollector(int count, Time now);

    void reached(int index, Time now);
    void lost(int index, Time now);

    // The one to follow now; -1 for none. To be asked again when isSettled() is false.
    int update(Time now);
    int current() const { return m_current; }
    // Whether time alone changes nothing.
    bool isSettled() const;

private:
    std::vector<std::optional<Time>> m_reachedAt; // of those that answer
    int m_current = -1;
    Time m_noneSince;
};

} // namespace highraven
