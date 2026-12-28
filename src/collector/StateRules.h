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
    // The wait is a guess from silence, and this is the state that it took the place of.
    std::optional<SessionState> guessedFrom = std::nullopt;
    bool hasOtherWork = false; // see hasOtherWorkAfter(), this event counted
};

// Whether what `event` asks for is a question, which a reminder and the work of other subagents
// leave open. A plain permission prompt, without a message, is not one.
bool isQuestion(const Event &event);

// Whether `event` is a turn's end with a question that can wait for as long as work goes on.
bool asksMeanwhile(const Event &event);

// Whether I broke the session's turn off, which ends it without having finished.
bool isBrokenOff(const Event &event);

// Why the last turn ended (Session::stopReason), given what was `current`.
QString stopReasonAfter(const Event &event, const QString &current);
// The same for whether it offered to archive the session (Session::offersArchive).
bool offersArchiveAfter(const Event &event, bool current);

// The state that `event` leads to. Nothing when it leaves the state, and an open question, alone.
std::optional<SessionState> stateAfter(const Event &event, const Situation &before);

// Whether `event` shows that the subagent, or with an empty ID the session's own agent, is not
// silent any more. A subagent that starts is also a sign of the one that started it.
bool speaksFor(const Event &event, const QString &subagentId);

// The wait on CI after `event`, as Event::waitPr has it, where `current` is the one before it.
QString ciWaitAfter(const Event &event, const QString &current);

// Whether something other than a subagent or CI goes on after `event`, as Event::background has it,
// where `current` is what was so before it.
bool hasOtherWorkAfter(const Event &event, bool current);

// Whether `event` says only something about the session, such as a summary: it leaves the state,
// the clocks, the archive and the title alone.
bool isAside(const Event &event);

} // namespace highraven
