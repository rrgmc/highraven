#include "collector/StateRules.h"

namespace highraven
{

namespace
{

constexpr char kStopError[] = "error";

bool isAnyOf(const std::optional<SessionState> &state, auto... candidates)
{
    return state && ((*state == candidates) || ...);
}

// The turn ended, or a minute has passed since it did.
SessionState afterTheTurn(const Situation &before)
{
    return before.subagents > 0 || before.waitsOnCi || before.hasOtherWork
               ? SessionState::Background
               : SessionState::Ready;
}

// Something in the session works.
std::optional<SessionState> atWork(const Event &event, const Situation &before)
{
    if (event.subagentId.isEmpty())
        return SessionState::Working;
    // A subagent's work after its turn has ended.
    if (isAnyOf(before.state, SessionState::Ready, SessionState::Idle, SessionState::Background))
        return SessionState::Background;
    if (isAnyOf(before.state, SessionState::Error, SessionState::Ended))
        return std::nullopt;
    // Only the subagent that asked can have had its answer.
    if (before.asked && before.needs && before.needs->subagentId != event.subagentId)
        return std::nullopt;
    return SessionState::Working;
}

std::optional<SessionState> stateByType(const Event &event, const Situation &before)
{
    switch (event.type) {
    case EventType::SessionStart:
        // After a compaction the session goes on with what it was doing.
        if (event.source == QLatin1String(kSourceCompact))
            return std::nullopt;
        return SessionState::Idle;
    case EventType::TurnStart:
    case EventType::ToolStart:
    case EventType::ToolEnd:
        return atWork(event, before);
    case EventType::InputRequired:
        // A plain notice about the wait that a question began.
        if (before.asked && !isQuestion(event))
            return std::nullopt;
        return SessionState::NeedsInput;
    case EventType::TurnEnd:
        if (event.needs)
            return SessionState::NeedsInput;
        if (event.stopReason == QLatin1String(kStopError))
            return SessionState::Error;
        return afterTheTurn(before);
    case EventType::TurnIdle:
        if (before.asked)
            return std::nullopt;
        return afterTheTurn(before);
    case EventType::TurnError:
        return SessionState::Error;
    case EventType::SubagentStart:
        if (isAnyOf(before.state, SessionState::Ready, SessionState::Idle))
            return SessionState::Background;
        return std::nullopt;
    case EventType::SubagentEnd:
        if (isAnyOf(before.state, SessionState::Background) && before.subagents == 0 &&
            !before.waitsOnCi && !before.hasOtherWork)
            return SessionState::Ready;
        return std::nullopt;
    case EventType::SessionEnd:
        return SessionState::Ended;
    case EventType::ContextCompact:
    case EventType::Summary:
    case EventType::PullRequestLink:
    case EventType::CiWaitEnd: // SessionTimeline ends the wait
        break;
    }
    return std::nullopt;
}

// Only work: a prompt of mine, or a turn's end, is about the whole session.
bool isOnlyWork(const Event &event)
{
    return event.type == EventType::ToolStart || event.type == EventType::ToolEnd ||
           (event.type == EventType::TurnStart && !event.subagentId.isEmpty());
}

} // namespace

bool isQuestion(const Event &event)
{
    return event.needs && (event.type == EventType::TurnEnd || !event.needs->message.isEmpty());
}

std::optional<SessionState> stateAfter(const Event &event, const Situation &before)
{
    if (!before.guessedFrom)
        return stateByType(event, before);
    if (speaksFor(event, before.needs ? before.needs->subagentId : QString())) {
        // Whoever was silent goes on, so it was no wait, or it is over.
        const Situation real{.state = before.guessedFrom,
                             .needs = std::nullopt,
                             .asked = false,
                             .subagents = before.subagents,
                             .waitsOnCi = before.waitsOnCi,
                             .guessedFrom = std::nullopt,
                             .hasOtherWork = before.hasOtherWork};
        const auto state = stateByType(event, real);
        return state ? state : before.guessedFrom;
    }
    // That another one works says nothing about who is silent.
    return isOnlyWork(event) ? std::nullopt : stateByType(event, before);
}

bool speaksFor(const Event &event, const QString &subagentId)
{
    return event.subagentId == subagentId ||
           (subagentId.isEmpty() && event.type == EventType::SubagentStart);
}

QString ciWaitAfter(const Event &event, const QString &current)
{
    switch (event.type) {
    case EventType::TurnEnd:
        // A question, or an error, wins over the wait.
        if (event.needs || event.stopReason == QLatin1String(kStopError))
            return {};
        return event.waitPr;
    case EventType::TurnStart:
    case EventType::TurnError:
    case EventType::SessionEnd:
        return {};
    default:
        return current;
    }
}

bool hasOtherWorkAfter(const Event &event, bool current)
{
    switch (event.type) {
    case EventType::TurnEnd:
        return event.background && !event.needs && event.stopReason != QLatin1String(kStopError);
    case EventType::SessionStart:
        return current && event.source == QLatin1String(kSourceCompact);
    case EventType::TurnStart:
    case EventType::ToolStart:
    case EventType::ToolEnd:
        return current && !event.subagentId.isEmpty();
    case EventType::TurnError:
    case EventType::SessionEnd:
        return false;
    default:
        return current;
    }
}

bool isAside(const Event &event)
{
    return event.type == EventType::Summary || event.type == EventType::PullRequestLink ||
           event.type == EventType::CiWaitEnd;
}

} // namespace highraven
