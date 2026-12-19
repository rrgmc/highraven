#pragma once

#include "ui/panels/DataPanel.h"

namespace highraven
{

class PanelRegistry;

// Adds the panels over sessions: "sessions", "activity" and "hours".
void addDataPanels(PanelRegistry &registry, const PanelServices &services);

} // namespace highraven
