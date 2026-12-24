#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/panels/PanelLook.h"

#include <QDialog>

#include <optional>

class QCheckBox;
class QComboBox;

namespace highraven
{

class CollectorData;
class FilterForm;
class PanelLookForm;

// All that can be set of a panel with the usage of the accounts, on one page.
class UsageSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // Without a look there is no title or colour to set, as for a panel that is on no dashboard.
    UsageSettingsDialog(const CollectorData &collector, const UsageSettings &settings,
                        QWidget *parent, const std::optional<PanelLook> &look = {});

    UsageSettings settings() const;
    std::optional<PanelLook> look() const;

private:
    const UsageSettings m_settings;
    PanelLookForm *m_look = nullptr;
    FilterForm *m_accounts = nullptr;
    FilterForm *m_agents = nullptr;
    QComboBox *m_order = nullptr;
    QCheckBox *m_modelLimits = nullptr;
    QCheckBox *m_ignoresDashboard = nullptr;
};

} // namespace highraven
