#pragma once

#include "watcher/AgentUsage.h"

#include <QByteArray>

namespace highraven
{

// What `claude -p "/usage" --output-format json` says (docs/claude-code.md, "The plan's limits"),
// from claudeUsageCommand() in ClaudeProgram.h. Its limits are text, and only their lines are read.
UsageAnswer claudeUsageIn(const QByteArray &output, Time now);

} // namespace highraven
