#pragma once

#include "ui/panels/DataPanel.h"

namespace highraven
{

class PanelRegistry;

// Adds the panels over sessions, "sessions", "activity", "notifications" and "hours", "usage"
// over their accounts, and "computers".
void addDataPanels(PanelRegistry &registry, const PanelServices &services);

} // namespace highraven
