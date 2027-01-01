#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/sessions/PlainSettingsDialog.h"

class QComboBox;

namespace highraven
{

// All that can be set of a panel with the usage of the accounts, on one page.
class UsageSettingsDialog : public PlainSettingsDialog
{
    Q_OBJECT

public:
    UsageSettingsDialog(const CollectorData &collector, const UsageSettings &settings,
                        QWidget *parent, const std::optional<mirante::PanelLook> &look = {},
                        const FilterAround &around = {});

    UsageSettings settings() const;

private:
    const UsageSettings m_settings;
    QComboBox *m_order = nullptr;
    QCheckBox *m_modelLimits = nullptr;
};

} // namespace highraven
