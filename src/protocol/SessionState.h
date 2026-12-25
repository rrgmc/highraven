#pragma once

#include <QString>

#include <optional>

namespace highraven
{

// What a session is doing (docs/protocol.md, "States").
enum class SessionState {
    Idle,       // open, no turn yet
    Working,    // a turn is running
    NeedsInput, // blocked on me
    Finished,   // the turn ended with nothing more to say
    Background, // the turn ended, and work goes on
    Error,      // the turn failed
    Ended,      // the session closed
    Unknown     // events arrive, and none has said what it is doing
};

// "needs_input", as the protocol writes it.
QString toText(SessionState state);
std::optional<SessionState> sessionStateFromText(QStringView text);

// As it reads to me: a finished turn asked nothing, so it is idle too (docs/milestones.md, M19).
// Filters, groups and words take the two as one.
constexpr SessionState asSeen(SessionState state)
{
    return state == SessionState::Finished ? SessionState::Idle : state;
}

} // namespace highraven
