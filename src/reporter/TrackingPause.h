#pragma once

#include <QString>

namespace highraven
{

class AppPaths;

// "Pause tracking": while it is on, the hooks of this computer's sessions do nothing, so what
// happens then is never sent, nor kept for later (docs/reporter.md, "Pausing"). The hook reads
// reporter/hook.json at every event, so it counts at once, and whether Reporter runs or not.

bool isTrackingPaused(const AppPaths &paths);
bool setTrackingPaused(const AppPaths &paths, bool paused, QString *error);

} // namespace highraven
