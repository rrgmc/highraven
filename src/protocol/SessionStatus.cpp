#include "protocol/SessionStatus.h"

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

using Kind = SessionStatus::Kind;
using Reason = SessionStatus::Reason;

constexpr NameOf<Kind> kKinds[] = {
    {Kind::NeedsYou, "needs_you"_L1},
    {Kind::PullBlocked, "pr_blocked"_L1},
    {Kind::ReadyToMerge, "ready_to_merge"_L1},
    {Kind::YourTurn, "your_turn"_L1},
    {Kind::NotLanded, "not_landed"_L1},
    {Kind::SetAside, "set_aside"_L1},
    {Kind::ReadyToArchive, "ready_to_archive"_L1},
    {Kind::Merged, "merged"_L1},
    {Kind::Waiting, "waiting"_L1},
    {Kind::Working, "working"_L1},
    {Kind::Idle, "idle"_L1},
    {Kind::Ended, "ended"_L1},
    {Kind::Unknown, "unknown"_L1},
};

constexpr NameOf<Reason> kReasons[] = {
    {Reason::ChecksFailed, "checks_failed"_L1},
    {Reason::Conflict, "conflict"_L1},
    {Reason::ChangesRequested, "changes_requested"_L1},
    {Reason::Queue, "queue"_L1},
    {Reason::Checks, "checks"_L1},
    {Reason::Review, "review"_L1},
    {Reason::Forge, "forge"_L1},
    {Reason::Open, "open"_L1},
    {Reason::Draft, "draft"_L1},
    {Reason::NoPull, "no_pr"_L1},
    {Reason::NotPushed, "not_pushed"_L1},
};

// Watcher tells a touch again only after this long, so a repository can have been worked in up to
// this much later than it says.
constexpr auto kTouchAgain = std::chrono::minutes(10);

// Where one open pull request stands.
SessionStatus statusOf(const PullStatus &pull)
{
    const auto is = [&pull](Kind kind, Reason reason) {
        return SessionStatus{kind, reason, pull.url, {}};
    };
    // A queue takes only what can be merged, so a check that failed there was not required.
    if (pull.mergeQueue > 0)
        return is(Kind::Waiting, Reason::Queue);
    if (pull.checks && pull.checks->failed > 0)
        return is(Kind::PullBlocked, Reason::ChecksFailed);
    // Nobody merges a draft yet, so its conflict can wait.
    if (!pull.draft && pull.mergeable == "conflicting"_L1)
        return is(Kind::PullBlocked, Reason::Conflict);
    if (pull.review == "changes_requested"_L1)
        return is(Kind::PullBlocked, Reason::ChangesRequested);
    if (pull.checks && pull.checks->running + pull.checks->queued > 0)
        return is(Kind::Waiting, Reason::Checks);
    if (pull.draft)
        return is(Kind::YourTurn, Reason::Draft);
    if (pull.review == "review_required"_L1)
        return is(Kind::Waiting, Reason::Review);
    // Right after a push there are none yet, so without any it is never called ready.
    if (pull.mayGetChecks())
        return is(Kind::Waiting, Reason::Checks);
    if (!pull.checks || pull.checks->passed == 0)
        return is(Kind::YourTurn, Reason::Open);
    if (pull.mergeable != "mergeable"_L1)
        return is(Kind::Waiting, Reason::Forge);
    return is(Kind::ReadyToMerge, Reason::None);
}

// What is mine to do comes before what goes on by itself.
int rankOf(Kind kind)
{
    switch (kind) {
    case Kind::PullBlocked:
        return 0;
    case Kind::ReadyToMerge:
        return 1;
    case Kind::YourTurn:
        return 2;
    default:
        return 3;
    }
}

// What the session's pull requests wait for me to move on, once it has stopped. A branch without
// one is work under way, and no trouble beside anything.
bool isTrouble(Kind kind)
{
    return kind == Kind::PullBlocked || kind == Kind::ReadyToMerge || kind == Kind::YourTurn;
}

// Work that no pull request has: on a branch of its own that the session worked in.
std::optional<SessionStatus> notLanded(const Session &session)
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
        if (why != "not_pushed"_L1 && repo.headSha == repo.firstSha)
            continue;
        return SessionStatus{Kind::NotLanded,
                             why == "not_pushed"_L1 ? Reason::NotPushed : Reason::NoPull,
                             {},
                             repo.branch};
    }
    return std::nullopt;
}

// What the forges say of a session that does nothing itself.
std::optional<SessionStatus> statusOfWork(const Session &session)
{
    QSet<QString> known;
    std::optional<SessionStatus> first;
    QString merged;
    bool isAllKnown = true;
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            known.insert(pull.url);
            if (pull.isOpen()) {
                SessionStatus status = statusOf(pull);
                if (!first || rankOf(status.kind) < rankOf(first->kind))
                    first = std::move(status);
            } else if (pull.state == "merged"_L1) {
                if (merged.isEmpty())
                    merged = pull.url;
            } else if (pull.state != "closed"_L1) {
                isAllKnown = false;
            }
        }
    }
    // It armed the merge itself, and only a trouble can stop that.
    const bool waits = !session.waitPr.isEmpty();
    if (first && (!waits || first->kind == Kind::PullBlocked || first->kind == Kind::Waiting))
        return first;
    if (waits)
        return SessionStatus{Kind::Waiting, Reason::Checks, first ? first->pull : QString(), {}};
    if (auto status = notLanded(session))
        return status;
    isAllKnown = isAllKnown && std::ranges::all_of(session.pulls, [&known](const PullLink &link) {
                     return known.contains(link.url);
                 });
    if (!merged.isEmpty() && isAllKnown)
        return SessionStatus{Kind::Merged, Reason::None, merged, {}};
    return std::nullopt;
}

} // namespace

QString toText(SessionStatus::Kind kind)
{
    return nameOf(kKinds, kind);
}

std::optional<SessionStatus::Kind> statusKindFromText(QStringView text)
{
    return valueOf(kKinds, text);
}

QString toText(SessionStatus::Reason reason)
{
    return nameOf(kReasons, reason);
}

SessionStatus::Reason statusReasonFromText(QStringView text)
{
    return valueOf(kReasons, text).value_or(Reason::None);
}

QJsonObject SessionStatus::toJson() const
{
    QJsonObject json{{"kind"_L1, toText(kind)}};
    put(json, "reason"_L1, toText(reason));
    put(json, "pull"_L1, pull);
    put(json, "branch"_L1, branch);
    return json;
}

SessionStatus SessionStatus::fromJson(const QJsonObject &json)
{
    return {statusKindFromText(json.value("kind"_L1).toString()).value_or(Kind::Unknown),
            statusReasonFromText(json.value("reason"_L1).toString()),
            json.value("pull"_L1).toString(), json.value("branch"_L1).toString()};
}

bool isAtWork(const Session &session)
{
    switch (session.state) {
    case SessionState::Working:
        return true;
    case SessionState::Background:
        return session.subagents > 0 || session.background || !session.waitPr.isEmpty();
    default:
        return false;
    }
}

bool isActiveNow(const Session &session, Time now)
{
    if (session.stuck || session.stale)
        return false;
    if (session.state == SessionState::Working)
        return true;
    if (session.state != SessionState::Background)
        return false;
    if (session.subagents > 0)
        return true;
    // A wait on CI alone is the forge's work.
    if (!session.background)
        return false;
    if (now - session.lastEventAt <= kActiveWithin)
        return true;
    // It said not long ago how far it is, and that the rest waits for nothing.
    const std::optional<Progress> &report = session.progress;
    return report && report->percent != 100 && report->after.isEmpty() &&
           !session.isProgressOutdated(now) &&
           (session.progressSchedule(now) || session.reportedLeft(now));
}

SessionStatuses statusesOf(const Session &session, Time now, std::chrono::milliseconds grace)
{
    const std::optional<SessionStatus> work = statusOfWork(session);
    // What only I move on. Merged and waiting have a chip of their own.
    const bool hasTrouble = work && isTrouble(work->kind);
    // Copied from the status only where it is one: gcc 13 at -O3 sees a copy of the whole optional
    // as maybe uninitialized.
    const auto withTrouble = [&work, hasTrouble](SessionStatus status) {
        SessionStatuses statuses{std::move(status), std::nullopt};
        if (hasTrouble)
            statuses.afterWork.emplace(*work);
        return statuses;
    };
    const bool isOffered = session.offersArchive && session.state == SessionState::Finished;
    const SessionStatus idle{session.state == SessionState::Ended ? Kind::Ended
                             : isOffered                          ? Kind::ReadyToArchive
                                                                  : Kind::Idle,
                             Reason::None,
                             {},
                             {}};
    switch (session.state) {
    case SessionState::NeedsInput:
    case SessionState::Error:
        // Both show: what it asks, and what its pull requests need.
        return withTrouble({Kind::NeedsYou, Reason::None, {}, {}});
    case SessionState::Working:
        return withTrouble({Kind::Working, Reason::None, {}, {}});
    case SessionState::Unknown:
        return {};
    case SessionState::Background:
        // A wait on CI alone is nobody's work: the forge's. A trouble waits beside it.
        if (session.subagents > 0 || session.background || session.waitPr.isEmpty())
            return withTrouble({Kind::Working, Reason::None, {}, {}});
        if (work && work->kind == Kind::PullBlocked)
            return withTrouble({Kind::Waiting, Reason::Checks, work->pull, {}});
        return {work.value_or(idle), std::nullopt};
    case SessionState::Finished:
    case SessionState::Idle:
    case SessionState::Ended:
        break;
    }
    // The session may go on with it by itself, as it often does: the trouble becomes the status a
    // while after it stopped. One that ended goes on with nothing.
    const auto isWithin = [&session, now](std::chrono::milliseconds time) {
        return session.state != SessionState::Ended && isSet(now) &&
               now < session.stateSince + time;
    };
    if (work && work->kind == Kind::NotLanded && isWithin(kNotLandedAfter))
        return {idle, std::nullopt};
    if (hasTrouble && isWithin(grace))
        return withTrouble(idle);
    // What is merged leaves nothing to do, and the offer says so of the whole session. All else
    // that the forges say comes before it: the agent may have missed that.
    if (isOffered && work && work->kind == Kind::Merged)
        return {{Kind::ReadyToArchive, Reason::None, work->pull, {}}, std::nullopt};
    // A finished turn asked nothing, and may never get another prompt.
    return {work.value_or(idle), std::nullopt};
}

SessionStatus statusOf(const Session &session)
{
    return statusesOf(session, kNoTime, std::chrono::milliseconds::zero()).status;
}

bool dependsOnMe(const Session &session)
{
    if (session.isSetAside() || (session.attention && !session.attention->counts))
        return false;
    if (session.stuck && session.state != SessionState::Ended)
        return true;
    return session.status.kind == Kind::NeedsYou;
}

bool isWorkedIn(const Session &session, qsizetype repo)
{
    // The first one is the last that was worked in: all there is to go by when none was since the
    // prompt, or when the prompt is not known.
    return repo == 0 || (isSet(session.lastPromptAt) &&
                         session.repos.at(repo).touchedAt + kTouchAgain > session.lastPromptAt);
}

bool isChangedIn(const Session &session, qsizetype repo)
{
    const Time changed = session.repos.at(repo).changedAt;
    return isSet(session.lastPromptAt) && isSet(changed) &&
           changed + kTouchAgain > session.lastPromptAt;
}

} // namespace highraven
