#pragma once

#include "platform/core/SteadyClock.h"

#include <QList>
#include <QtTypes>

#include <chrono>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace highraven
{

// Decides which machine shows a notice: the one in use (docs/collector.md, "The machine in use").
// Each machine that would show it sends a claim, and asks again when it is told to wait. All of it
// is in memory only, and nothing of it is logged. When in doubt, two machines show a notice rather
// than none.
class ClaimDesk
{
public:
    struct Timing {
        // From the first claim, for the others to come.
        std::chrono::milliseconds gather{1500};
        // After that, for the winner to hear of it. Then it is taken for gone, and the next one
        // that asks shows the notice.
        std::chrono::milliseconds collect{1000};
        // While the others wait for the winner.
        std::chrono::milliseconds askAgain{250};
        // What was decided is known for longer than a machine takes a notice for new (10 minutes),
        // so that one that wakes up later does not show it again.
        std::chrono::milliseconds keep = std::chrono::minutes(15);
    };
    using Time = SteadyClock::time_point;
    using Clock = std::function<Time()>;

    struct Claim {
        qint64 machine = 0;
        // Since its user last used it. Nothing when it cannot tell.
        std::optional<std::chrono::milliseconds> idle;
        // This wait was shown already, there or on another machine: nobody else shows it, but for
        // one that was told to.
        bool shown = false;
    };
    struct Verdict {
        std::optional<std::chrono::milliseconds> wait; // not yet: ask again after this
        bool show = false;

        bool operator==(const Verdict &) const = default;
    };

    static constexpr std::size_t kMaxNotices = 200;

    explicit ClaimDesk(const Timing &timing, Clock clock = SteadyClock::now);

    Verdict claim(qint64 notice, const Claim &claim);
    // How many machines have claimed it and wait for the verdict.
    int claimants(qint64 notice) const;

private:
    struct Round {
        struct Claimant {
            qint64 machine = 0;
            std::optional<Time> lastInput;
        };
        Time begun;
        std::vector<Claimant> claimants; // the first one first, and none once it is decided
        bool isDecided = false;
        QList<qint64> winners;
        bool isSettled = false; // somebody shows it, or has
    };

    static void decide(Round &round);
    void makeRoom(Time now);

    const Timing m_timing;
    const Clock m_clock;
    std::map<qint64, Round> m_rounds; // by the notice
};

} // namespace highraven
