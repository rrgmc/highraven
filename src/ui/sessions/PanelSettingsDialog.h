#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/panels/PanelLook.h"
#include "ui/sessions/FilterForm.h"

#include <QDialog>

#include <optional>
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
class ColourChooser;
class GroupEditor;
class PanelLookForm;

// All that can be set of a panel over sessions: its title and its colour, its filter and what its
// lines say, for a session list its groups, its order and its switches, and for the hours what they
// count as time. Under the title and the colour, each kind has a tab of its own, and one of the
// filter is marked while something is chosen in it.
class PanelSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // The filter, and which of these columns show. With a count, the tab Time too. Without a look
    // there is no title or colour to set, as for a panel that is on no dashboard.
    PanelSettingsDialog(const CollectorData &collector, const FilterSettings &settings,
                        const QList<GroupLevel> &columns, QWidget *parent,
                        const std::optional<PanelLook> &look = {});
    PanelSettingsDialog(const CollectorData &collector, const SessionListSettings &settings,
                        QWidget *parent, const std::optional<PanelLook> &look = {});

    SessionFilter filter() const;
    // Of the one kind and of the other.
    FilterSettings filterSettings() const;
    SessionListSettings settings() const;
    std::optional<PanelLook> look() const;

private:
    void build(const std::optional<PanelLook> &look);
    void addPages();
    // A tab that scrolls. Gives where its content goes.
    QVBoxLayout *addPage(const QString &name, const QString &title);
    FilterForm *addFilter(QVBoxLayout *column, FilterForm::Part part);
    void addView();
    void addColours();
    // How the list shows something that File > Settings has a switch for: as every list does, or in
    // one of these two ways, whatever the switch says.
    QComboBox *addChoice(CardForm *form, const QString &title, const QString &name,
                         const QString &off, const QString &on, bool isOnInAll,
                         std::optional<bool> chosen);
    QCheckBox *addSwitch(CardForm *form, const QString &text, const QString &name, bool isOn);
    void addTime(const HoursCount &count);
    QSpinBox *addMinutes(int at, int most, const QString &name);
    void clearFilter();
    void markFilters();
    void fit();

    const CollectorData &m_collector;
    const bool m_isList;
    // As the tabs were filled: one for each kind.
    const SessionListSettings m_settings;
    const FilterSettings m_filterSettings;
    const QList<GroupLevel> m_offered;
    QTabWidget *m_pages = nullptr;
    PanelLookForm *m_lookForm = nullptr;
    QPushButton *m_clear = nullptr;
    FilterForm *m_stateFilter = nullptr;
    FilterForm *m_placeFilter = nullptr;
    QCheckBox *m_dashboardFilter = nullptr;
    GroupEditor *m_group = nullptr;
    QComboBox *m_order = nullptr;
    QCheckBox *m_needsInputFirst = nullptr;
    QComboBox *m_direction = nullptr; // of an order that can go both ways
    QCheckBox *m_tasks = nullptr;
    QCheckBox *m_summaries = nullptr;
    QCheckBox *m_repositories = nullptr;
    QCheckBox *m_pulls = nullptr;
    QCheckBox *m_context = nullptr;
    QCheckBox *m_times = nullptr;
    QComboBox *m_stateLook = nullptr;
    QComboBox *m_statusLook = nullptr;
    QComboBox *m_titlePlace = nullptr;
    QCheckBox *m_archived = nullptr;
    QCheckBox *m_detailsBeside = nullptr;
    QComboBox *m_groupColouring = nullptr;
    ColourChooser *m_groupColour = nullptr;
    QCheckBox *m_highlightsLatest = nullptr;
    QCheckBox *m_stripes = nullptr;
    QList<std::pair<GroupLevel, QCheckBox *>> m_columns;
    QComboBox *m_counts = nullptr;
    QSpinBox *m_longestWait = nullptr;
    QCheckBox *m_background = nullptr;
    QComboBox *m_listed = nullptr;
    QSpinBox *m_least = nullptr;
};

} // namespace highraven
