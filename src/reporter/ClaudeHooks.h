#pragma once

#include "reporter/AgentHooks.h"

namespace highraven
{

// Our hooks in Claude Code's settings.json (docs/claude-code.md, "Writing the hook into the
// settings").
const HooksFormat &claudeHooks();

} // namespace highraven
