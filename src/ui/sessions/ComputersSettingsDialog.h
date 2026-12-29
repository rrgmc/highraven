#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/sessions/PlainSettingsDialog.h"

namespace highraven
{

// All that can be set of a panel with the computers, on one page.
class ComputersSettingsDialog : public PlainSettingsDialog
{
    Q_OBJECT

public:
    ComputersSettingsDialog(const CollectorData &collector, const FilterSettings &settings,
                            QWidget *parent, const std::optional<PanelLook> &look = {},
                            const FilterAround &around = {});

    FilterSettings settings() const;

private:
    const FilterSettings m_settings;
};

} // namespace highraven
