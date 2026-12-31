#include "protocol/SessionStatus.h"

#include "protocol/Json.h"
#include "protocol/Names.h"
#include "protocol/Session.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

using Kind = SessionStatus::Kind;

constexpr NameOf<Kind> kKinds[] = {
    {Kind::NeedsYou, "needs_you"_L1}, {Kind::Failed, "failed"_L1},
    {Kind::Working, "working"_L1},    {Kind::Background, "background"_L1},
    {Kind::Waiting, "waiting"_L1},    {Kind::Finished, "finished"_L1},
    {Kind::Idle, "idle"_L1},          {Kind::SetAside, "set_aside"_L1},
    {Kind::Ended, "ended"_L1},        {Kind::Unknown, "unknown"_L1},
};

// Watcher tells a touch again only after this long, so a repository can have been worked in up to
// this much later than it says.
constexpr auto kTouchAgain = std::chrono::minutes(10);

} // namespace

QString toText(SessionStatus::Kind kind)
{
    return nameOf(kKinds, kind);
}

std::optional<SessionStatus::Kind> statusKindFromText(QStringView text)
{
    return valueOf(kKinds, text);
}

QJsonObject SessionStatus::toJson() const
{
    return {{"kind"_L1, toText(kind)}};
}

SessionStatus SessionStatus::fromJson(const QJsonObject &json)
{
    return {statusKindFromText(json.value("kind"_L1).toString()).value_or(Kind::Unknown)};
}

SessionStatus statusOf(const Session &session)
{
    switch (session.state) {
    case SessionState::NeedsInput:
        return {Kind::NeedsYou};
    case SessionState::Error:
        return {Kind::Failed};
    case SessionState::Working:
        return {Kind::Working};
    case SessionState::Background:
        // A wait on CI alone is the forge's work, and nobody's here.
        return {session.subagents == 0 && !session.background && !session.waitPr.isEmpty()
                    ? Kind::Waiting
                    : Kind::Background};
    case SessionState::Finished:
        return {Kind::Finished};
    case SessionState::Idle:
        return {Kind::Idle};
    case SessionState::Ended:
        return {Kind::Ended};
    case SessionState::Unknown:
        break;
    }
    return {Kind::Unknown};
}

StatusThen statusThen(const Session &session)
{
    return {statusOf(session).kind, session.needsApproval()};
}

QStringList namesOf(const StatusThen &status)
{
    QStringList names{toText(status.kind)};
    if (status.kind == Kind::NeedsYou && status.needsApproval)
        names << QString::fromLatin1(kNeedsApproval);
    return names;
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
           (session.progressSchedule(now) || session.reportedLeft(now) > std::chrono::seconds(0));
}

bool dependsOnMe(const Session &session)
{
    if (session.isSetAside() || (session.attention && !session.attention->counts))
        return false;
    if (session.stuck && session.state != SessionState::Ended)
        return true;
    return session.status.kind == Kind::NeedsYou || session.status.kind == Kind::Failed;
}

std::optional<WorkStatus::Kind> workBadge(const Session &session)
{
    if (session.status.kind != Kind::Finished || !session.work || !session.work->isLeft)
        return std::nullopt;
    const WorkStatus::Kind work = session.work->kind;
    switch (work) {
    case WorkStatus::Kind::ReadyToMerge:
    case WorkStatus::Kind::Merged:
    case WorkStatus::Kind::TagPassed:
    case WorkStatus::Kind::Pushed:
        return work;
    case WorkStatus::Kind::PullBlocked:
    case WorkStatus::Kind::NotLanded:
    case WorkStatus::Kind::Unknown:
        break;
    }
    return std::nullopt;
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
