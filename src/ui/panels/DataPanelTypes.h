#pragma once

#include "ui/panels/DataPanel.h"

namespace highraven
{

class PanelRegistry;

// Adds the panels over sessions, "sessions", "activity", "notifications" and "hours", and "usage"
// over their accounts.
void addDataPanels(PanelRegistry &registry, const PanelServices &services);

} // namespace highraven
