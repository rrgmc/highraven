#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

struct PullStatus;
struct Session;

// Whose move it is, and why (docs/protocol.md, "Status"). The state is what the agent reports; the
// status is made from it and from what the forges say of the session's work.
struct SessionStatus {
    enum class Kind {
        NeedsYou,       // it asks something, or its turn failed
        PullBlocked,    // it stopped, and its pull request cannot go on
        ReadyToMerge,   // a pull request only has to be merged
        YourTurn,       // a pull request that is a draft, or has no check that passed
        NotLanded,      // it stopped, with work on a branch that has no pull request
        SetAside,       // it needs me, and I said that I see to it later
        ReadyToArchive, // it stopped, says that nothing is left to do, and offers to be archived
        Merged,         // every pull request is merged, and nothing is left open
        Waiting,        // on a forge, or on a review
        Working,        // a turn, a subagent or something in the background
        Idle,           // a finished turn with nothing more to say, or open with no turn yet
        Ended,          // closed, and there is nothing more to say of it
        Unknown
    };
    enum class Reason {
        None,
        ChecksFailed,
        Conflict,
        ChangesRequested,
        Queue,  // in the merge queue
        Checks, // they run, or the session waits on them
        Review, // nobody has approved it yet
        Forge,  // it has not worked out yet whether it can be merged
        Open,   // a pull request without checks, whose merging is nobody's but mine to judge
        Draft,
        NoPull, // the branch is pushed
        NotPushed
    };

    Kind kind = Kind::Unknown;
    Reason reason = Reason::None;
    QString pull = {};   // the address of the pull request that the reason is about
    QString branch = {}; // for NoPull and NotPushed

    QJsonObject toJson() const;
    static SessionStatus fromJson(const QJsonObject &json);
    bool operator==(const SessionStatus &) const = default;
};

// "pr_blocked", as the protocol writes it.
QString toText(SessionStatus::Kind kind);
std::optional<SessionStatus::Kind> statusKindFromText(QStringView text);
QString toText(SessionStatus::Reason reason);
// None for one that only a newer version knows.
SessionStatus::Reason statusReasonFromText(QStringView text);

// What a session's status says, and the trouble of its pull requests that waits beside it
// while the session is at work, and for a while after (docs/protocol.md, "Status").
struct SessionStatuses {
    SessionStatus status;
    std::optional<SessionStatus> afterWork;
};

// How long a session rests before its work without a pull request is its status: a session commits
// as it goes, and opens the pull request at the end.
inline constexpr std::chrono::minutes kNotLandedAfter{30};

// Whether the session works on by itself: a turn runs, or a subagent, a task of its own, or a wait
// on CI that it armed itself goes on after it.
bool isAtWork(const Session &session);

// How long a session that only has a task of its own counts as active after its last event.
inline constexpr std::chrono::minutes kActiveWithin{10};
// Something happens in it now, not only by its state (docs/protocol.md, "Active now"): a turn, a
// subagent, or a task of its own that is not silent. Such a task can also be a server that was
// left running, or a script that waits for a review, and nothing tells those from work.
bool isActiveNow(const Session &session, Time now);

// From the session's state, repositories and `forge`, at `now`: a trouble that its pull requests
// have is the status only once the session has stopped for `grace`. A session that stopped before
// `now - grace` has its trouble as the status. Work without a pull request has kNotLandedAfter in
// place of `grace`, and is never beside the status.
SessionStatuses statusesOf(const Session &session, Time now, std::chrono::milliseconds grace);
// The same with no grace: as long after the session stopped as it takes.
SessionStatus statusOf(const Session &session);

// Whether it waits for a decision of mine (docs/milestones.md, "Depends on me, or not"): it asks
// something, failed or may be stuck. How its pull requests or branch stand never counts: a blocked
// or ready one can wait for as long as I like. Nor does one that I set aside, or whose level leaves
// it out (Session::attention).
bool dependsOnMe(const Session &session);

// Whether the session works in that one of its repositories: since its last prompt, or else last of
// all.
bool isWorkedIn(const Session &session, qsizetype repo);
// Whether it edited a file or committed there since its last prompt. Never when that is not known.
bool isChangedIn(const Session &session, qsizetype repo);

} // namespace highraven
