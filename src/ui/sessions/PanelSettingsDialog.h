#pragma once

#include "ui/data/PanelSettings.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QPushButton;
class QScrollArea;

namespace highraven
{

class CollectorData;
class FilterForm;
class GroupEditor;

// What a panel over sessions shows: its filter, and for a session list also its groups, its order
// and its switches. It says when that is not what is saved, and offers to save it or to go back.
class PanelSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // Only the filter.
    PanelSettingsDialog(const CollectorData &collector, const SessionFilter &filter,
                        const SessionFilter &saved, QWidget *parent);
    PanelSettingsDialog(const CollectorData &collector, const SessionListSettings &settings,
                        const SessionListSettings &saved, QWidget *parent);

    SessionFilter filter() const;
    SessionListSettings settings() const;
    // Whether it was accepted to be saved too, and not only until the program ends.
    bool isToSave() const { return m_isToSave; }

private:
    void build();
    void showSettings(const SessionListSettings &settings);
    void updateSaved();
    void fit();

    const CollectorData &m_collector;
    const bool m_isList;
    SessionListSettings m_settings; // as the form was filled
    const SessionListSettings m_saved;
    bool m_isToSave = false;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_unsaved = nullptr;
    QPushButton *m_clear = nullptr;
    QPushButton *m_save = nullptr;
    FilterForm *m_filter = nullptr;
    GroupEditor *m_group = nullptr;
    QComboBox *m_order = nullptr;
    QCheckBox *m_tasks = nullptr;
    QCheckBox *m_summaries = nullptr;
    QCheckBox *m_ended = nullptr;
    QCheckBox *m_archived = nullptr;
};

} // namespace highraven
