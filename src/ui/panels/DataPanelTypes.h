#pragma once

#include "ui/panels/DataPanel.h"

namespace mirante
{
class PanelRegistry;
} // namespace mirante

namespace highraven
{

// Adds the panels over sessions, "sessions", "counts", "activity", "notifications" and "hours",
// "usage" over their accounts, and "computers".
void addDataPanels(mirante::PanelRegistry &registry, const PanelServices &services);

} // namespace highraven
