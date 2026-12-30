#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

struct BranchPush;
struct Session;

// How a session's pull requests and branch stand (docs/protocol.md, "Work"). It is worked out from
// what the forges say, and is never a part of the session's status: that says what it is doing.
struct WorkStatus {
    enum class Kind {
        Unknown,
        PullBlocked,  // a pull request cannot go on
        ReadyToMerge, // a pull request only has to be merged
        NotLanded,    // it stopped, with work on a branch that has no pull request
        Merged,       // it stopped, every pull request is merged, and nothing is left open
        TagPassed,    // it stopped, and every check of the tag that it pushed last passed
        Pushed        // it stopped, and pushed to the default branch without a pull request
    };
    enum class Reason {
        None,
        ChecksFailed,
        Conflict,
        ChangesRequested,
        NoPull, // the branch is pushed
        NotPushed
    };

    Kind kind = Kind::Unknown;
    Reason reason = Reason::None;
    QString pull = {};   // the address of the pull request that it is about
    QString branch = {}; // for NotLanded and Pushed
    // The session stopped a while ago and left it so. Until then it may still see to it.
    bool isLeft = false;
    QString tag = {}; // for TagPassed

    QJsonObject toJson() const;
    static WorkStatus fromJson(const QJsonObject &json);
    bool operator==(const WorkStatus &) const = default;
};

// "pr_blocked", as the protocol writes it.
QString toText(WorkStatus::Kind kind);
QString toText(WorkStatus::Reason reason);

// How long a session rests before its work without a pull request counts as left: a session commits
// as it goes, and opens the pull request at the end.
inline constexpr std::chrono::minutes kNotLandedAfter{30};

// From the session's state, repositories and `forge`, at `now`. What its pull requests wait for is
// left only once the session has stopped for `grace`. Nothing when there is nothing to do or to
// tell, such as with a draft or a review that is missing: the pull request's chip says that.
std::optional<WorkStatus> workOf(const Session &session, Time now, std::chrono::milliseconds grace);

// The session's last push to a repository's default branch, by its `forge`. Null when there is
// none.
const BranchPush *lastLanding(const Session &session);

} // namespace highraven
