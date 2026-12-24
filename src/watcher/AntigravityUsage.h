#pragma once

#include "platform/core/ChildProcess.h"
#include "watcher/AgentUsage.h"

#include <QByteArray>

#include <optional>

namespace highraven
{

// `agy usage --json` (docs/antigravity.md, "The plan's limits").
std::optional<ChildCommand> antigravityUsageCommand(const UsageCall &call, QString *error);
UsageAnswer antigravityUsageIn(const QByteArray &output);

} // namespace highraven
