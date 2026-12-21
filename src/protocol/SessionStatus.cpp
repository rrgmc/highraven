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

// Reporter tells a touch again only after this long, so a repository can have been worked in up to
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
    if (pull.mergeable == "conflicting"_L1)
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

SessionStatus statusOf(const Session &session)
{
    switch (session.state) {
    case SessionState::NeedsInput:
    case SessionState::Error:
        return {Kind::NeedsYou, Reason::None, {}, {}};
    case SessionState::Working:
        return {Kind::Working, Reason::None, {}, {}};
    case SessionState::Unknown:
        return {};
    case SessionState::Background:
        // Only a wait on CI is nobody's work.
        if (session.subagents > 0 || session.background || session.waitPr.isEmpty())
            return {Kind::Working, Reason::None, {}, {}};
        break;
    case SessionState::Ready:
    case SessionState::Idle:
    case SessionState::Ended:
        break;
    }
    if (auto status = statusOfWork(session))
        return *status;
    // A finished turn asked nothing, and may never get another prompt.
    return {session.state == SessionState::Ended ? Kind::Ended : Kind::Idle, Reason::None, {}, {}};
}

bool dependsOnMe(const Session &session)
{
    if (session.stuck && session.state != SessionState::Ended)
        return true;
    switch (session.status.kind) {
    case Kind::NeedsYou:
    case Kind::PullBlocked:
    case Kind::ReadyToMerge:
    case Kind::YourTurn:
    case Kind::NotLanded:
        return true;
    case Kind::Merged:
    case Kind::Waiting:
    case Kind::Working:
    case Kind::Idle:
    case Kind::Ended:
    case Kind::Unknown:
        break;
    }
    return false;
}

bool isWorkedIn(const Session &session, qsizetype repo)
{
    // The first one is the last that was worked in: all there is to go by when none was since the
    // prompt, or when the prompt is not known.
    return repo == 0 || (isSet(session.lastPromptAt) &&
                         session.repos.at(repo).touchedAt + kTouchAgain > session.lastPromptAt);
}

} // namespace highraven
