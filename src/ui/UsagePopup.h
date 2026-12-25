#pragma once

#include "ui/PanelPopup.h"

namespace highraven
{

class PanelRegistry;
class UsagePanel;

// The usage of all accounts under its button in the toolbar (docs/design.md, "Account usage"). It
// is as high as its lines are, also when that changes while it is open.
class UsagePopup : public PanelPopup
{
    Q_OBJECT

public:
    // Whether the registry has the panel that it shows.
    static bool isPossible(const PanelRegistry &registry);

    UsagePopup(const PanelRegistry &registry, QWidget *button);

    void open();

private:
    void fit();

    UsagePanel *m_usage = nullptr;
};

} // namespace highraven
