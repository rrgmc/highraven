#pragma once

#include "reporter/Agent.h"

namespace highraven
{

// OpenAI Codex, its command line and its app (docs/codex.md). With CodexHooks, CodexTools and
// CodexTranscript the only place that knows its names and fields.
const Agent &codexAgent();

// Its hooks as neutral events (docs/codex.md, "Events used").
std::optional<AgentEvent> readCodexEvent(const HandOver &handOver);

} // namespace highraven
