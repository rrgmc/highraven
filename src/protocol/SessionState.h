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
    Finished,   // the turn ended, and asked nothing
    Background, // the turn ended, and work goes on
    Error,      // the turn failed
    Ended,      // the session closed
    Unknown     // events arrive, and none has said what it is doing
};

// "needs_input", as the protocol writes it.
QString toText(SessionState state);
std::optional<SessionState> sessionStateFromText(QStringView text);

} // namespace highraven
