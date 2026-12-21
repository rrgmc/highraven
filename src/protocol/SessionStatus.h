#pragma once

#include <QJsonObject>
#include <QString>

#include <optional>

namespace highraven
{

struct PullStatus;
struct Session;

// Whose move it is, and why (docs/protocol.md, "Status"). The state is what the agent reports; the
// status is made from it and from what the forges say of the session's work.
struct SessionStatus {
    enum class Kind {
        NeedsYou,     // it asks something, or its turn failed
        PullBlocked,  // it stopped, and its pull request cannot go on
        ReadyToMerge, // a pull request only has to be merged
        YourTurn,     // a pull request that only I move on: a draft, or one with no check passed
        NotLanded,    // it stopped, with work on a branch that has no pull request
        Merged,       // every pull request is merged, and nothing is left open
        Waiting,      // on a forge, or on a review
        Working,      // a turn, a subagent or something in the background
        Idle,         // a finished turn with nothing more to say, or open with no turn yet
        Ended,        // closed, and there is nothing more to say of it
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
    QString pull;   // the address of the pull request that the reason is about
    QString branch; // for NoPull and NotPushed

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

// From the session's state, repositories and `forge`.
SessionStatus statusOf(const Session &session);

// Whether it waits on me (docs/milestones.md, "Depends on me, or not"): it asks something, failed,
// may be stuck, or has a pull request or a branch that only I move on.
bool dependsOnMe(const Session &session);

// Whether the session works in that one of its repositories: since its last prompt, or else last of
// all.
bool isWorkedIn(const Session &session, qsizetype repo);

} // namespace highraven
