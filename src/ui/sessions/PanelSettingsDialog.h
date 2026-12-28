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
class ColorChooser;
class GroupEditor;
class LayoutPreview;
class PanelLookForm;
class SessionLayouts;

// All that can be set of a panel over sessions: its title and its color, its filter and what its
// lines say, for a session list its groups, its order and its layout, and for the hours what they
// count as time. Under the title and the color, each kind has a tab of its own, and one of the
// filter is marked while something is chosen in it.
class PanelSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // The filter, and which of these columns show. With a count, the tab Time too. Without a look
    // there is no title or color to set, as for a panel that is on no dashboard.
    PanelSettingsDialog(const CollectorData &collector, const FilterSettings &settings,
                        const QList<GroupLevel> &columns, QWidget *parent,
                        const std::optional<PanelLook> &look = {});
    PanelSettingsDialog(CollectorData &collector, const SessionListSettings &settings,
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
    void addColors();
    void addSorting(CardForm *form);
    void addLayout(CardForm *form);
    // The choice of a layout, with this one chosen.
    void showLayouts(const QString &chosen);
    void showPreview(); // of the chosen one
    QCheckBox *addSwitch(CardForm *form, const QString &text, const QString &name, bool isOn);
    void addTime(const HoursCount &count);
    QSpinBox *addMinutes(int at, int most, const QString &name);
    void clearFilter();
    void markFilters();
    void fit();

    const CollectorData &m_collector;
    SessionLayouts *const m_layouts = nullptr; // of a session list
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
    QCheckBox *m_ignoresDashboard = nullptr;
    GroupEditor *m_group = nullptr;
    QComboBox *m_order = nullptr;
    QCheckBox *m_groupColumns = nullptr;
    QCheckBox *m_groupIcons = nullptr;
    QCheckBox *m_needsInputFirst = nullptr;
    QCheckBox *m_favoritesFirst = nullptr;
    QComboBox *m_direction = nullptr; // of an order that can go both ways
    QComboBox *m_thenBy = nullptr;    // of the others, with its own direction
    QComboBox *m_thenDirection = nullptr;
    QComboBox *m_finished = nullptr;
    QComboBox *m_layout = nullptr;
    LayoutPreview *m_preview = nullptr;
    QCheckBox *m_detailsBeside = nullptr;
    QComboBox *m_groupColoring = nullptr;
    ColorChooser *m_groupColor = nullptr;
    QList<std::pair<GroupLevel, QCheckBox *>> m_columns;
    QComboBox *m_counts = nullptr;
    QSpinBox *m_longestWait = nullptr;
    QCheckBox *m_background = nullptr;
    QComboBox *m_listed = nullptr;
    QSpinBox *m_least = nullptr;
};

} // namespace highraven
