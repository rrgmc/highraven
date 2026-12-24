#pragma once

#include "watcher/AgentUsage.h"

#include <QJsonObject>

namespace highraven
{

// What account/rateLimits/read of Codex's app server says (docs/codex.md, "The app server").
UsageAnswer codexUsageIn(const QJsonObject &result);

} // namespace highraven
