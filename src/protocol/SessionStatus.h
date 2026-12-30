#pragma once

#include "protocol/Time.h"
#include "protocol/WorkStatus.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <chrono>
#include <optional>

namespace highraven
{

struct Session;

// What a session is doing now, in a word that can be read at a glance (docs/protocol.md, "Status").
// It is made from the state that the agent reports, and never says how a pull request stands: that
// is WorkStatus.
struct SessionStatus {
    enum class Kind {
        NeedsYou,   // it asked something, and stopped for me
        Failed,     // its turn ended with an error
        Working,    // a turn is running
        Background, // its turn ended, and its own tasks or subagents go on
        Waiting,    // its turn ended, and it waits only for CI
        Finished,   // its turn ended, and it asked nothing
        Idle,       // open, with no turn yet
        SetAside,   // it needs me, and I said that I see to it later
        Ended,      // closed
        Unknown
    };

    Kind kind = Kind::Unknown;

    QJsonObject toJson() const;
    static SessionStatus fromJson(const QJsonObject &json);
    bool operator==(const SessionStatus &) const = default;
};

// "needs_you", as the protocol writes it.
QString toText(SessionStatus::Kind kind);
std::optional<SessionStatus::Kind> statusKindFromText(QStringView text);

// From its state alone, so never SetAside, which only the collector knows.
SessionStatus statusOf(const Session &session);

// The status that a session had at some time, as a filter asks for it.
struct StatusThen {
    SessionStatus::Kind kind = SessionStatus::Kind::Unknown;
    bool needsApproval = false; // Session::needsApproval()

    bool operator==(const StatusThen &) const = default;
};
// The one of its state, so never SetAside.
StatusThen statusThen(const Session &session);

// What a filter calls an approval. It is no status of its own, but a part of "needs_you", so a
// filter for that one has it too (docs/protocol.md, "Status").
inline constexpr char kNeedsApproval[] = "needs_approval";
// All that a filter can call it by: "needs_you", and "needs_approval" for an approval.
QStringList namesOf(const StatusThen &status);

// Whether the session works on by itself: a turn runs, or a subagent, a task of its own, or a wait
// on CI that it armed itself goes on after it.
bool isAtWork(const Session &session);

// How long a session that only has a task of its own counts as active after its last event.
inline constexpr std::chrono::minutes kActiveWithin{10};
// Something happens in it now, not only by its state (docs/protocol.md, "Active now"): a turn, a
// subagent, or a task of its own that is not silent. Such a task can also be a server that was
// left running, or a script that waits for a review, and nothing tells those from work.
bool isActiveNow(const Session &session, Time now);

// Whether it waits for a decision of mine (docs/milestones.md, "Depends on me, or not"): it asks
// something, failed or may be stuck. How its pull requests or branch stand never counts. Nor does
// one that I set aside, or whose level leaves it out (Session::attention).
bool dependsOnMe(const Session &session);

// What the badge beside a finished session says of its work: ReadyToMerge once it left it so, or
// how it landed: Merged, with all its pull requests merged and none open, TagPassed or Pushed.
// Nothing for any other. It tells these from a session that finished only for now, as the status is
// "Finished" for all.
std::optional<WorkStatus::Kind> workBadge(const Session &session);

// Whether the session works in that one of its repositories: since its last prompt, or else last of
// all.
bool isWorkedIn(const Session &session, qsizetype repo);
// Whether it edited a file or committed there since its last prompt. Never when that is not known.
bool isChangedIn(const Session &session, qsizetype repo);

} // namespace highraven
