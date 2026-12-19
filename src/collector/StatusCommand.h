#pragma once

#include "platform/core/AppPaths.h"

namespace highraven
{

// "highraven-collector status": says on stdout whether the collector of this data folder answers,
// and how many sessions it has. Gives the exit code: 0 when it answers, 1 when not. Needs a
// QCoreApplication.
int printCollectorStatus(const AppPaths &paths);

} // namespace highraven
