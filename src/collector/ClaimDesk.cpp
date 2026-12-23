#include "collector/ClaimDesk.h"

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

ClaimDesk::ClaimDesk(const Timing &timing, Clock clock)
    : m_timing(timing), m_clock(std::move(clock))
{
}

ClaimDesk::Verdict ClaimDesk::claim(qint64 notice, const Claim &claim)
{
    // Never 0, as the one who asks would then come too early.
    const auto wait = [](Time::duration left) {
        return Verdict{std::max(std::chrono::ceil<std::chrono::milliseconds>(left), 1ms), false};
    };
    const Time now = m_clock();
    if (!m_rounds.contains(notice)) {
        makeRoom(now);
        m_rounds.emplace(notice, Round{now, {}, false, {}, false});
    }
    Round &round = m_rounds.at(notice);

    if (claim.shown) {
        // Once a machine was told to show it, only that one can take it back: it may ask again
        // because the first yes never came.
        if (round.isSettled)
            round.winners.removeAll(claim.machine);
        else
            round = Round{round.begun, {}, true, {}, true};
        return {};
    }
    const Time decision = round.begun + m_timing.gather;
    if (!round.isDecided && now < decision) {
        if (std::ranges::find(round.claimants, claim.machine, &Round::Claimant::machine) ==
            round.claimants.end()) {
            // As a moment, so that it does not matter who asks first.
            std::optional<Time> lastInput;
            if (claim.idle)
                lastInput = now - *claim.idle;
            round.claimants.push_back({claim.machine, lastInput});
        }
        return wait(decision - now);
    }
    if (!round.isDecided)
        decide(round);
    const bool hasWon = round.winners.contains(claim.machine);
    if (!hasWon) {
        if (round.isSettled)
            return {};
        const Time gone = decision + m_timing.collect;
        if (!round.winners.isEmpty() && now < gone)
            return wait(std::min<Time::duration>(m_timing.askAgain, gone - now));
        round.winners.append(claim.machine);
    }
    round.isSettled = true;
    return {std::nullopt, true};
}

void ClaimDesk::decide(Round &round)
{
    const Round::Claimant *best = nullptr;
    for (const Round::Claimant &claimant : round.claimants) {
        if (!claimant.lastInput)
            round.winners.append(claimant.machine); // it may be the one in use
        else if (!best || *claimant.lastInput > *best->lastInput)
            best = &claimant;
    }
    if (best)
        round.winners.append(best->machine);
    round.claimants.clear();
    round.isDecided = true;
}

int ClaimDesk::claimants(qint64 notice) const
{
    const auto round = m_rounds.find(notice);
    return round == m_rounds.end() ? 0 : static_cast<int>(round->second.claimants.size());
}

void ClaimDesk::makeRoom(Time now)
{
    std::erase_if(m_rounds,
                  [&](const auto &round) { return now - round.second.begun > m_timing.keep; });
    // The oldest notices have the lowest numbers.
    while (m_rounds.size() >= kMaxNotices)
        m_rounds.erase(m_rounds.begin());
}

} // namespace highraven
