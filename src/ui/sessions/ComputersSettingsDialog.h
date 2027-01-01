#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/sessions/PlainSettingsDialog.h"

class QComboBox;

namespace highraven
{

// All that can be set of a panel with the computers, on one page.
class ComputersSettingsDialog : public PlainSettingsDialog
{
    Q_OBJECT

public:
    ComputersSettingsDialog(const CollectorData &collector, const ComputersSettings &settings,
                            QWidget *parent, const std::optional<mirante::PanelLook> &look = {},
                            const FilterAround &around = {});

    ComputersSettings settings() const;

private:
    const ComputersSettings m_settings;
    QComboBox *m_view = nullptr;
};

} // namespace highraven
