#pragma once

#include "reporter/AgentEvent.h"

namespace highraven
{

// Claude Code's hooks as neutral events (docs/claude-code.md, "Events used"; docs/protocol.md,
// "Event types"). The only place that knows their names and fields.
std::optional<AgentEvent> readClaudeEvent(const HandOver &handOver);

// Where a session with this ID of Remote Control can be opened (docs/claude-code.md, "Links to a
// session in the desktop app"): "session_…", or "cse_…" as the transcript writes it. Takes the
// links away with anything else.
void addClaudeRemoteLinks(Event &event, const QString &remoteSession);

// The skill that has a session write its own summary, as it is typed: /highraven-summary.
inline const QString kSummarySkill = QStringLiteral("highraven-summary");

} // namespace highraven
