#pragma once

#include "protocol/Time.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <chrono>
#include <optional>

namespace highraven
{

// What the collector asks a forge, and the answer, the same for GitHub and GitLab.

// One question about one repository: about a pull request when `number` is set, about a tag when
// `tag` is, else any of the three things below them.
struct ForgeItem {
    QString path; // "example/shop", or "group/subgroup/project" on GitLab
    int number = 0;
    QString tag; // its commit, and the checks of that

    bool wantsDefaultBranch = false;
    bool wantsPull = false;   // the newest open or merged one of `branch`
    bool wantsCommit = false; // the checks of `headSha`
    // Also the steps of the checks of `number` or of `headSha`. They cost more of the quota.
    bool wantsSteps = false;
    QString branch;
    QString headSha; // in lower case
};

// One check of a commit: a check run or a commit status of GitHub, or a job of GitLab.
struct ForgeCheck {
    enum class State { Passed, Failed, Running, Queued, Skipped };

    QString name;
    QString url;
    State state = State::Queued;
    Time startedAt{};   // not set when the forge does not say
    Time completedAt{}; // likewise, and for a run that says nothing about how long it takes
    // Only on GitHub, and only when they were asked for: 0 for not known.
    int steps = 0;
    int stepsDone = 0;
    QString step = {};  // the one that goes on
    QString stage = {}; // only on GitLab, which gives the jobs in the order of these
};

struct ForgePull {
    int number = 0;
    QString url;
    QString title;
    QString state;   // "open", "merged" or "closed"
    Time mergedAt{}; // not set when the forge does not say
    bool draft = false;
    QString headBranch;
    QString headSha;
    QString review;    // as PullStatus::review
    QString mergeable; // as PullStatus::mergeable
    int mergeQueue = 0;
    int mergeQueueSeconds = 0; // until it is merged, as the forge says; 0 when it does not
    // Of a forge that does not say so: since when it is in there, and how long others took.
    Time queuedAt{};
    int usualQueueSeconds = 0;
    QList<ForgeCheck> checks;
};

struct ForgeCommit {
    enum class Status { Known, NotPushed, NoAccess };

    Status status = Status::Known;
    QString sha; // of a tag: the commit that it names, in lower case
    QList<ForgeCheck> checks;
};

struct ForgeResult {
    enum class Kind {
        Answered,
        NoAccess, // the token cannot see the repository, or the pull request is not there
        Retry     // the forge could not say: ask again
    };

    Kind kind = Kind::Retry;
    QString defaultBranch;
    std::optional<ForgePull> pull;
    std::optional<ForgeCommit> commit;
    std::optional<ForgeCommit> tag; // NotPushed when there is no such tag
};

// How much the forge still lets a token ask.
struct ForgeQuota {
    qint64 limit = 0;
    qint64 remaining = 0;
    Time resetAt{};

    bool isLow() const { return limit > 0 && remaining * 10 < limit; } // under a tenth
};

// The answer to one call.
struct ForgeAnswer {
    enum class Outcome {
        Answered,
        Rejected,    // the forge refuses the token
        RateLimited, // until `retryAfter` from now, else until quota->resetAt
        Failed       // the network, or the forge itself: see `error`
    };

    Outcome outcome = Outcome::Failed;
    QList<ForgeResult> results; // one for each item, in their order, whatever the outcome
    std::optional<ForgeQuota> quota;
    std::optional<std::chrono::seconds> retryAfter;
    QString error;        // for the log
    QStringList warnings; // for the log too: what the token may not read of a repository it sees
};

} // namespace highraven
