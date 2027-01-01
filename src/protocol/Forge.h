#pragma once

#include "protocol/BranchPush.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

// What GitHub and GitLab say about a session's repositories (docs/collector.md, "Pull requests and
// CI"). The collector adds it to a session once a forge has answered.

// The checks of a pull request or of a commit, counted.
struct Checks {
    struct Failing {
        QString name;
        QString url;

        QJsonObject toJson() const;
        static Failing fromJson(const QJsonObject &json);
        bool operator==(const Failing &) const = default;
    };
    // One of them that counts, or a stage of many, while they go on. What is below `state` is only
    // of one that runs.
    struct Job {
        QString name;
        QString state;     // as that of all
        Time startedAt{};  // not set when it is not known
        int tookSeconds{}; // the last time that it passed; 0 when it is not known
        // Of a forge that tells its steps: how many are done, and the one that goes on. Those of a
        // stage are its jobs.
        int stepsDone{};
        int steps{};
        QString step = {};

        bool isDone() const; // passed or failed
        // How much of it is done, in percent: by the time that it took, or else by its steps. 0 for
        // one that runs when neither is known.
        int share(Time now) const;

        QJsonObject toJson() const;
        static Job fromJson(const QJsonObject &json);
        bool operator==(const Job &) const = default;
    };

    QString state; // "passed", "failed", "running" or "queued"
    int total = 0;
    int passed = 0;
    int failed = 0;
    int running = 0;
    int queued = 0;
    int skipped = 0;
    QList<Failing> failing; // can be fewer than `failed`
    // Without the skipped ones, in the order of a bar: done, running, queued. Empty once none goes
    // on, and for more than kMostDrawnSteps.
    QList<Job> jobs;
    // In place of `jobs` when they are too many: those of GitLab, in the order of the pipeline.
    QList<Job> stages;
    std::optional<int> etaSeconds; // when they were polled; only when it is known
    bool isOverdue = false;        // they took longer than usual when they were polled
    int overdueSeconds = 0;        // by how much then; 0 when it is not known

    int done() const { return passed + failed; }
    int counted() const { return done() + running + queued; } // the skipped ones have no part
    bool goOn() const { return running + queued > 0; }
    // What a bar of them is made of. Empty when nobody said, as an older collector does not.
    const QList<Job> &pieces() const { return jobs.isEmpty() ? stages : jobs; }

    // How long they still take, those to come too, by what was known at `polledAt`. From 0 down
    // when they are overdue, by so much, or 0 when nobody knows by how much. Only a poll can tell
    // that they are: until the next one they are in their last second.
    // Nothing when it is not known, or when no poll came since they should have ended.
    std::optional<std::chrono::seconds> left(Time polledAt, Time now) const;

    QJsonObject toJson() const;
    static Checks fromJson(const QJsonObject &json);
    bool operator==(const Checks &) const = default;
};

// A pull or merge request, as it was polled.
struct PullStatus {
    QString url;
    int number = 0;
    QString title;
    QString state;      // "open", "merged" or "closed"; empty when it was never read
    Time mergedAt{};    // the forge's own time; not set for a merged one whose time is not known
    Time mergeSeenAt{}; // the first poll that found it merged
    bool draft = false;
    QString headBranch;
    QString headSha;
    Time headSince{};  // the first poll that found it at that commit
    QString review;    // "approved", "changes_requested" or "review_required"
    QString mergeable; // "mergeable", "conflicting" or "unknown"
    int mergeQueue = 0;        // its place, from 1
    int mergeQueueSeconds = 0; // until it is merged, when it was polled; 0 when it is not known
    // The session has commits for it that the forge does not have, so all this is of an older one.
    bool isUnpushed = false;
    QString status; // "no_access"
    std::optional<Checks> checks;
    Time polledAt{};

    bool isOpen() const;
    // How long it still takes in the merge queue. Nothing when it is not known, or when no poll
    // came since it should have been merged.
    std::optional<std::chrono::seconds> queueLeft(Time now) const;
    // Whether its commit was so new at the last poll that its checks may not have been there yet.
    bool mayGetChecks() const;

    QJsonObject toJson() const;
    static PullStatus fromJson(const QJsonObject &json);
    bool operator==(const PullStatus &) const = default;
};

// The head commit of a repository whose branch has no pull request.
struct CommitStatus {
    QString sha;
    bool isOnDefaultBranch = false; // its failure is the branch's, not the session's
    std::optional<Checks> checks;
    QString status; // "not_pushed" or "no_access"
    Time polledAt{};

    QJsonObject toJson() const;
    static CommitStatus fromJson(const QJsonObject &json);
    bool operator==(const CommitStatus &) const = default;
};

// A tag that the session pushed (Session::tags): the checks of the commit that it names, which are
// those of a release as a rule.
struct TagStatus {
    QString name;
    QString url; // its page on the forge
    QString sha; // empty until the forge has said
    std::optional<Checks> checks;
    QString status; // "not_pushed" or "no_access"
    Time polledAt{};

    QJsonObject toJson() const;
    static TagStatus fromJson(const QJsonObject &json);
    bool operator==(const TagStatus &) const = default;
};

// One of a session's repositories (Session::repos), found by `dir` and `repo`. One without a `dir`
// holds the pull requests and tags of a repository that the session does not work in.
struct RepoStatus {
    QString dir;
    QString repo;
    QString status;          // "token_failing", "no_access" or "not_pushed"
    QList<PullStatus> pulls; // open ones first, then the newest
    std::optional<CommitStatus> commit;
    QList<TagStatus> tags; // the newest first
    // The session's last push to the default branch, at the first line of its repository.
    std::optional<BranchPush> pushed = {};

    QJsonObject toJson() const;
    static RepoStatus fromJson(const QJsonObject &json);
    bool operator==(const RepoStatus &) const = default;
};

// Whether a check failed on an open pull request, on a head commit that is not on the default
// branch, or on the commit of a tag that the session pushed.
bool hasFailingChecks(const QList<RepoStatus> &repos);

} // namespace highraven
