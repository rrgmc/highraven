#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/sessions/FilterForm.h"

#include <QDialog>

#include <utility>

class QCheckBox;
class QComboBox;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QVBoxLayout;

namespace highraven
{

class CardForm;
class CollectorData;
class GroupEditor;

// What a panel over sessions shows: its filter and what its lines say, for a session list its
// groups, its order and its switches, and for the hours what they count as time. Each kind has a
// tab of its own, and one of the filter is marked while something is chosen in it. It says when all
// that is not what is saved, and offers to save it or to go back.
class PanelSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // The filter, and which of these columns show. With a count, the tab Time too.
    PanelSettingsDialog(const CollectorData &collector, const FilterSettings &settings,
                        const FilterSettings &saved, const QList<GroupLevel> &columns,
                        QWidget *parent);
    PanelSettingsDialog(const CollectorData &collector, const SessionListSettings &settings,
                        const SessionListSettings &saved, QWidget *parent);

    SessionFilter filter() const;
    // Of the one kind and of the other.
    FilterSettings filterSettings() const;
    SessionListSettings settings() const;
    // Whether it was accepted to be saved too, and not only until the program ends.
    bool isToSave() const { return m_isToSave; }

private:
    void build();
    // Fills the tabs with the members.
    void showSettings();
    // A tab that scrolls. Gives where its content goes.
    QVBoxLayout *addPage(const QString &name, const QString &title);
    FilterForm *addFilter(QVBoxLayout *column, FilterForm::Part part);
    void addView();
    void goBack(); // to what is saved
    QCheckBox *addSwitch(CardForm *form, const QString &text, const QString &name, bool isOn);
    void addTime(const HoursCount &count);
    QSpinBox *addMinutes(int at, int most, const QString &name);
    void clearFilter();
    void updateSaved();
    void fit();

    const CollectorData &m_collector;
    const bool m_isList;
    // As the form was filled, and what is saved: one pair for each kind.
    SessionListSettings m_settings;
    const SessionListSettings m_saved;
    FilterSettings m_filterSettings;
    const FilterSettings m_savedFilter;
    const QList<GroupLevel> m_offered;
    bool m_isToSave = false;
    QTabWidget *m_pages = nullptr;
    QWidget *m_unsaved = nullptr;
    QPushButton *m_clear = nullptr;
    QPushButton *m_save = nullptr;
    FilterForm *m_stateFilter = nullptr;
    FilterForm *m_placeFilter = nullptr;
    QCheckBox *m_dashboardFilter = nullptr;
    GroupEditor *m_group = nullptr;
    QComboBox *m_order = nullptr;
    QComboBox *m_direction = nullptr; // of an order that can go both ways
    QCheckBox *m_tasks = nullptr;
    QCheckBox *m_summaries = nullptr;
    QCheckBox *m_repositories = nullptr;
    QCheckBox *m_pulls = nullptr;
    QCheckBox *m_context = nullptr;
    QCheckBox *m_times = nullptr;
    QCheckBox *m_archived = nullptr;
    QList<std::pair<GroupLevel, QCheckBox *>> m_columns;
    QComboBox *m_counts = nullptr;
    QSpinBox *m_longestWait = nullptr;
    QCheckBox *m_background = nullptr;
    QComboBox *m_listed = nullptr;
    QSpinBox *m_least = nullptr;
};

} // namespace highraven
