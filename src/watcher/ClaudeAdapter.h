#pragma once

#include "protocol/Failure.h"
#include "watcher/Agent.h"

namespace highraven
{

// Claude Code. With ClaudeTools and ClaudeTranscript the only place that knows its names and
// fields.
const Agent &claudeAgent();

// Its hooks as neutral events (docs/claude-code.md, "Events used"; docs/protocol.md,
// "Event types").
std::optional<AgentEvent> readClaudeEvent(const HandOver &handOver);

// Where a session with this ID of Remote Control can be opened (docs/claude-code.md, "Links to a
// session in the desktop app"): "session_…", or "cse_…" as the transcript writes it. Takes the
// links away with anything else.
void addClaudeRemoteLinks(Event &event, const QString &remoteSession);

// What both kinds of ID have behind their "session_" or "cse_", or empty for anything else.
QString claudeRemoteId(const QString &remoteSession);

// Whether I did not write this prompt: Claude Code goes on by itself with it, or another session
// or the desktop app sent it. When that is not sure, it counts as mine.
bool isClaudesOwnPrompt(const QString &prompt);

// What Claude Code's name of an error means, or nothing for one that says too little.
std::optional<Failure> claudeFailure(const QString &error);

// The skill that has a session write its own summary, as it is typed: /highraven-summary.
inline const QString kSummarySkill = QStringLiteral("highraven-summary");
inline const QString kProgressSkill = QStringLiteral("highraven-progress");
// Behind either of them: ends what an interval set up.
inline const QString kStopReports = QStringLiteral("stop");

} // namespace highraven
