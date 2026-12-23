#pragma once

#include "platform/core/SteadyClock.h"
#include "protocol/NoticeRules.h"

#include <QObject>
#include <QTimer>
#include <QtTypes>

#include <chrono>
#include <functional>
#include <map>
#include <optional>

namespace highraven
{

class Board;

// Decides whether a notice goes to the phones, the viewers and ntfy (docs/collector.md, "Phones
// only when away"): with NoticeRules::Phones::Away, only when no computer was used lately. It
// learns that from the claims that the computers send for the notice (collector/ClaimDesk.h), so it
// waits for as long as those do, and it changes nothing of them. The board keeps what is decided,
// and holds back what is not. When in doubt the notice goes.
//
// Every notice is decided: with no claim in time, after a restart, when the setting is turned off,
// and after a failure of the database, as soon as that works again.
class PhoneDesk : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        // How long the first claim may take. After that no computer is on, or none follows this
        // collector.
        std::chrono::milliseconds firstClaim = std::chrono::seconds(5);
        // From the first claim, for the others to come: ClaimDesk::Timing::gather.
        std::chrono::milliseconds gather{1500};
        // After the database failed.
        std::chrono::milliseconds again = std::chrono::seconds(1);
    };
    // One that no change of the system's time moves.
    using Time = SteadyClock::time_point;
    using Clock = std::function<Time()>;

    // What was undecided when the collector stopped goes, once the event loop runs. The board must
    // outlive this. Throws a StoreError when the database fails.
    PhoneDesk(Board &board, const NoticeRules &rules, const Timing &timing,
              Clock clock = SteadyClock::now);

    // From now on. With Phones::Always, what is undecided goes.
    void setRules(const NoticeRules &rules);
    // A computer asked whether to show the notice. `idle` is since its user last used it, and
    // nothing when it cannot tell. Changes nothing for a notice that is decided. Never throws, and
    // leaves the work for later, as the computer waits for its answer.
    void claimed(qint64 notice, std::optional<std::chrono::milliseconds> idle);
    // Decides what is due. It comes by itself; only a test with a clock of its own calls it.
    void look();

private:
    struct Waiting {
        Time due;
        bool isClaimed = false;
        std::optional<Time> lastInput; // the latest of all computers, until it is decided
        std::optional<bool> goes;      // once it is decided, until the board has it
    };

    void guard(const std::function<void()> &work);
    void adopt(std::optional<bool> decided = std::nullopt);
    void lookLater();

    Board &m_board;
    NoticeRules m_rules;
    const Timing m_timing;
    const Clock m_clock;
    std::map<qint64, Waiting> m_waiting; // by the notice
    bool m_mustAdopt = false;            // the board has new ones, and could not say which
    bool m_hasFailed = false;
    QTimer m_timer;
};

} // namespace highraven
