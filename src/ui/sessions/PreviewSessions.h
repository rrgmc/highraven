#pragma once

#include "ui/data/CollectorData.h"

#include <vector>

namespace highraven
{

// The invented sessions of the preview of a layout, as they are at `now`. Together they have every
// part that a layout can show or hide: one asks something, one is at work with a list of tasks, one
// has many branches, more of them with a problem than most layouts show, and one failed. They
// differ in their project and machine, and agree in their account and agent.
std::vector<SessionPointer> previewSessions(Time now);

} // namespace highraven
