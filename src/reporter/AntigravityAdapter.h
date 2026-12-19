#pragma once

#include "reporter/Agent.h"

namespace highraven
{

// Google Antigravity, its app and its command line (docs/antigravity.md). With AntigravityHooks,
// AntigravityTools and AntigravityTranscript the only place that knows its names and fields.
const Agent &antigravityAgent();

// Its hooks as neutral events (docs/antigravity.md, "Events used").
std::optional<AgentEvent> readAntigravityEvent(const HandOver &handOver);

} // namespace highraven
