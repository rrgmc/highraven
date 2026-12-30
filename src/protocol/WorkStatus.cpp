#include "protocol/WorkStatus.h"

#include "protocol/Json.h"
#include "protocol/Names.h"
#include "protocol/Session.h"

#include <QSet>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

using Kind = WorkStatus::Kind;
using Reason = WorkStatus::Reason;

constexpr NameOf<Kind> kKinds[] = {
    {Kind::Unknown, "unknown"_L1},
    {Kind::PullBlocked, "pr_blocked"_L1},
    {Kind::ReadyToMerge, "ready_to_merge"_L1},
    {Kind::NotLanded, "not_landed"_L1},
    {Kind::Merged, "merged"_L1},
    {Kind::TagPassed, "tag_passed"_L1},
    {Kind::Pushed, "pushed"_L1},
};

constexpr NameOf<Reason> kReasons[] = {
    {Reason::ChecksFailed, "checks_failed"_L1},
    {Reason::Conflict, "conflict"_L1},
    {Reason::ChangesRequested, "changes_requested"_L1},
    {Reason::NoPull, "no_pr"_L1},
    {Reason::NotPushed, "not_pushed"_L1},
};

// What one open pull request waits for that only I or the session can do. Nothing while it waits
// for something else, and for one that nobody can call ready.
std::optional<WorkStatus> workOf(const PullStatus &pull)
{
    const auto blockedBy = [&pull](Reason reason) {
        return WorkStatus{Kind::PullBlocked, reason, pull.url, {}};
    };
    // A queue takes only what can be merged, so a check that failed there was not required.
    if (pull.mergeQueue > 0)
        return std::nullopt;
    if (pull.checks && pull.checks->failed > 0)
        return blockedBy(Reason::ChecksFailed);
    // Nobody merges a draft yet, so its conflict can wait.
    if (!pull.draft && pull.mergeable == "conflicting"_L1)
        return blockedBy(Reason::Conflict);
    if (pull.review == "changes_requested"_L1)
        return blockedBy(Reason::ChangesRequested);
    // Right after a push there are no checks yet, so without any it is never called ready.
    const bool havePassed = pull.checks && pull.checks->passed > 0 && pull.checks->running == 0 &&
                            pull.checks->queued == 0;
    if (pull.draft || !havePassed || pull.review == "review_required"_L1 ||
        pull.mergeable != "mergeable"_L1)
        return std::nullopt;
    return WorkStatus{Kind::ReadyToMerge, Reason::None, pull.url, {}};
}

const BranchPush *landingIn(const Session &session, const QString &repo)
{
    const auto status = std::ranges::find_if(session.forge, [&repo](const RepoStatus &known) {
        return known.pushed && known.pushed->repo.compare(repo, Qt::CaseInsensitive) == 0;
    });
    return status == session.forge.end() ? nullptr : &*status->pushed;
}

// Whether the forge can have the branch's commit only from the session's push to the default
// branch, as after a merge on this computer: it never pushed the branch itself.
bool hasLandedByPush(const Session &session, const Repo &repo)
{
    return landingIn(session, repo.repo) &&
           std::ranges::none_of(session.pushes, [&repo](const BranchPush &push) {
               return push.branch == repo.branch &&
                      push.repo.compare(repo.repo, Qt::CaseInsensitive) == 0;
           });
}

// Work that no pull request has: on a branch of its own that the session worked in.
std::optional<WorkStatus> notLanded(const Session &session)
{
    for (qsizetype i = 0; i < session.repos.size(); ++i) {
        const Repo &repo = session.repos.at(i);
        // A worktree is made for work. Any other checkout may only have been read.
        if (!repo.isWorktree && !isWorkedIn(session, i))
            continue;
        const auto status = std::ranges::find_if(session.forge, [&repo](const RepoStatus &known) {
            return known.dir == repo.dir && known.repo == repo.repo;
        });
        // The forge speaks of a commit only when no pull request covers it.
        if (status == session.forge.end() || !status->commit || status->commit->isOnDefaultBranch ||
            repo.branch.isEmpty())
            continue;
        const QString &why = status->commit->status;
        if (why == "no_access"_L1)
            continue;
        // A branch that was only made, such as by a worktree for a question, holds no work.
        if (why != "not_pushed"_L1 &&
            (repo.headSha == repo.firstSha || hasLandedByPush(session, repo)))
            continue;
        return WorkStatus{Kind::NotLanded,
                          why == "not_pushed"_L1 ? Reason::NotPushed : Reason::NoPull,
                          {},
                          repo.branch};
    }
    return std::nullopt;
}

// The checks of a tag. Nothing while there are none.
std::optional<Checks> checksOf(const Session &session, const TagLink &tag)
{
    for (const RepoStatus &repo : session.forge) {
        if (repo.repo.compare(tag.repo, Qt::CaseInsensitive) != 0)
            continue;
        const auto status = std::ranges::find(repo.tags, tag.name, &TagStatus::name);
        if (status != repo.tags.end() && status->checks &&
            status->checks->passed + status->checks->failed + status->checks->running +
                    status->checks->queued >
                0)
            return status->checks;
    }
    return std::nullopt;
}

// Whether the checks of what was pushed still run, where they are known.
bool isChecked(const Session &session, const BranchPush &push)
{
    return !push.sha.isEmpty() &&
           std::ranges::any_of(session.forge, [&push](const RepoStatus &repo) {
               return repo.commit && repo.commit->sha.startsWith(push.sha) && repo.commit->checks &&
                      repo.commit->checks->running + repo.commit->checks->queued > 0;
           });
}

// What landed last, once nothing is left open: a tag, the pull requests, or a push. `merged` is one
// of the pull requests when all of them are merged, and `mergedAt` when the last one was.
std::optional<WorkStatus> landed(const Session &session, const QString &merged, Time mergedAt)
{
    const BranchPush *push = lastLanding(session);
    bool isTagOpen = false;
    if (!session.tags.isEmpty()) {
        const TagLink &tag = session.tags.first();
        // A release is often followed by a push, such as of the next version's number. That is no
        // other work unless I asked for something since.
        const bool isLast =
            !push || push->pushedAt <= tag.linkedAt || session.myPromptAt <= tag.linkedAt;
        const std::optional<Checks> checks = checksOf(session, tag);
        const bool havePassed = checks && checks->passed > 0 && checks->failed == 0 &&
                                checks->running == 0 && checks->queued == 0;
        if (havePassed && isLast && (merged.isEmpty() || mergedAt <= tag.linkedAt)) {
            WorkStatus work{Kind::TagPassed};
            work.tag = tag.name;
            return work;
        }
        isTagOpen = checks && !havePassed && isLast;
    }
    if (!merged.isEmpty())
        return WorkStatus{Kind::Merged, Reason::None, merged, {}};
    if (push && !isTagOpen && !isChecked(session, *push))
        return WorkStatus{Kind::Pushed, Reason::None, {}, push->branch};
    return std::nullopt;
}

// What the forges say, whatever the session does now.
std::optional<WorkStatus> workOf(const Session &session)
{
    QSet<QString> known;
    std::optional<WorkStatus> first;
    QString merged;
    Time mergedAt{};
    bool hasOpen = false;
    bool isAllKnown = true;
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            known.insert(pull.url);
            if (pull.isOpen()) {
                hasOpen = true;
                std::optional<WorkStatus> work = workOf(pull);
                // One that is blocked comes before one that is ready.
                if (work && (!first ||
                             (work->kind == Kind::PullBlocked && first->kind != Kind::PullBlocked)))
                    first = std::move(work);
            } else if (pull.state == "merged"_L1) {
                if (merged.isEmpty())
                    merged = pull.url;
                mergedAt =
                    std::max(mergedAt, isSet(pull.mergedAt) ? pull.mergedAt : pull.mergeSeenAt);
            } else if (pull.state != "closed"_L1) {
                isAllKnown = false;
            }
        }
    }
    // While it waits on CI it armed the merge itself, and only a trouble can stop that.
    if (!session.waitPr.isEmpty())
        return first && first->kind == Kind::PullBlocked ? first : std::nullopt;
    if (first || hasOpen)
        return first;
    if (auto work = notLanded(session))
        return work;
    isAllKnown = isAllKnown && std::ranges::all_of(session.pulls, [&known](const PullLink &link) {
                     return known.contains(link.url);
                 });
    if (!isAllKnown)
        return std::nullopt;
    return landed(session, merged, mergedAt);
}

// What landed is done, so there is nothing that the session may still see to.
bool hasLanded(Kind kind)
{
    return kind == Kind::Merged || kind == Kind::TagPassed || kind == Kind::Pushed;
}

bool hasStopped(SessionState state)
{
    return state == SessionState::Finished || state == SessionState::Idle ||
           state == SessionState::Ended;
}

} // namespace

QString toText(WorkStatus::Kind kind)
{
    return nameOf(kKinds, kind);
}

QString toText(WorkStatus::Reason reason)
{
    return nameOf(kReasons, reason);
}

QJsonObject WorkStatus::toJson() const
{
    QJsonObject json{{"kind"_L1, toText(kind)}};
    put(json, "reason"_L1, toText(reason));
    put(json, "pull"_L1, pull);
    put(json, "branch"_L1, branch);
    put(json, "left"_L1, isLeft);
    put(json, "tag"_L1, tag);
    return json;
}

WorkStatus WorkStatus::fromJson(const QJsonObject &json)
{
    return {valueOf(kKinds, json.value("kind"_L1).toString()).value_or(Kind::Unknown),
            valueOf(kReasons, json.value("reason"_L1).toString()).value_or(Reason::None),
            json.value("pull"_L1).toString(),
            json.value("branch"_L1).toString(),
            json.value("left"_L1).toBool(),
            json.value("tag"_L1).toString()};
}

std::optional<WorkStatus> workOf(const Session &session, Time now, std::chrono::milliseconds grace)
{
    if (session.state == SessionState::Unknown)
        return std::nullopt;
    std::optional<WorkStatus> work = workOf(session);
    if (!work)
        return std::nullopt;
    // One that ended goes on with nothing.
    const auto isWithin = [&session, now](std::chrono::milliseconds time) {
        return session.state != SessionState::Ended && isSet(now) &&
               now < session.stateSince + time;
    };
    work->isLeft = hasStopped(session.state) &&
                   !isWithin(work->kind == Kind::NotLanded ? kNotLandedAfter
                             : hasLanded(work->kind)       ? std::chrono::milliseconds::zero()
                                                           : grace);
    // What is under way, or done, is nothing to say of a session that goes on.
    if (!work->isLeft && (work->kind == Kind::NotLanded || hasLanded(work->kind)))
        return std::nullopt;
    return work;
}

const BranchPush *lastLanding(const Session &session)
{
    const BranchPush *last = nullptr;
    for (const RepoStatus &repo : session.forge) {
        if (repo.pushed && (!last || repo.pushed->pushedAt > last->pushedAt))
            last = &*repo.pushed;
    }
    return last;
}

} // namespace highraven
