#pragma once

#include "protocol/Event.h"
#include "protocol/SessionState.h"

#include <optional>

namespace highraven
{

// The rules that turn events into states (docs/protocol.md, "States"), with no memory of their own.
// They take a session's events in the order in which they happened: SessionTimeline sees to that.

// What an event finds.
struct Situation {
    std::optional<SessionState> state; // none for a session's first event
    std::optional<Needs> needs;        // what the session waits on me for, while it does
    bool asked = false;                // that wait is a question: see isQuestion()
    int subagents = 0;                 // still running, this event counted
    bool waitsOnCi = false;            // this event counted
};

// Whether what `event` asks for is a question, which a reminder and the work of other subagents
// leave open. A plain permission prompt, without a message, is not one.
bool isQuestion(const Event &event);

// The state that `event` leads to. Nothing when it leaves the state, and an open question, alone.
std::optional<SessionState> stateAfter(const Event &event, const Situation &before);

// The wait on CI after `event`, as Event::waitPr has it, where `current` is the one before it.
QString ciWaitAfter(const Event &event, const QString &current);

// Whether `event` says only something about the session, such as a summary: it leaves the state,
// the clocks, the archive and the title alone.
bool isAside(const Event &event);

} // namespace highraven
