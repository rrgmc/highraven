#pragma once

#include "ui/data/PanelSettings.h"

#include <QDialog>

class QCheckBox;
class QComboBox;

namespace highraven
{

class CollectorData;
class FilterForm;
class GroupEditor;

// What a panel over sessions shows: its filter, and for a session list also its groups, its order
// and its switches.
class PanelSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // Only the filter.
    PanelSettingsDialog(const CollectorData &collector, const SessionFilter &filter,
                        QWidget *parent);
    PanelSettingsDialog(const CollectorData &collector, const SessionListSettings &settings,
                        QWidget *parent);

    SessionFilter filter() const;
    SessionListSettings settings() const;

private:
    void build(const CollectorData &collector, const SessionFilter &filter, bool isList);

    SessionListSettings m_settings;
    FilterForm *m_filter = nullptr;
    GroupEditor *m_group = nullptr;
    QComboBox *m_order = nullptr;
    QCheckBox *m_summaries = nullptr;
    QCheckBox *m_ended = nullptr;
    QCheckBox *m_archived = nullptr;
};

} // namespace highraven
