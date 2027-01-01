#pragma once

#include "mirante/dashboard/panels/PanelLook.h"
#include "ui/data/PanelSettings.h"
#include "ui/sessions/FilterAround.h"
#include "ui/sessions/FilterForm.h"

#include <QDialog>

#include <optional>
#include <utility>

class QCheckBox;
class QComboBox;
class QPushButton;
class QScrollArea;
class QSpinBox;
class QTabWidget;
class QVBoxLayout;

namespace mirante
{
class CardForm;
class ColorChooser;
class PanelLookForm;
} // namespace mirante

namespace highraven
{

class ChoiceBar;
class CollectorData;
class CountsPreview;
class GroupEditor;
class LayoutPreview;
class SessionLayouts;

// All that can be set of a panel over sessions: its title and its color, its filter and what its
// lines say, for a session list its groups, its order and its layout, for the counts their groups
// and how they show, and for the hours what they count as time. Under the title and the color, each
// kind has a tab of its own, and one of the filter is marked while something is chosen in it.
class PanelSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // The filter, and which of these columns show. With a count, the tab Time too. Without a look
    // there is no title or color to set, as for a panel that is on no dashboard.
    PanelSettingsDialog(const CollectorData &collector, const FilterSettings &settings,
                        const QList<GroupLevel> &columns, QWidget *parent,
                        const std::optional<mirante::PanelLook> &look = {},
                        const FilterAround &around = {});
    PanelSettingsDialog(CollectorData &collector, const SessionListSettings &settings,
                        QWidget *parent, const std::optional<mirante::PanelLook> &look = {},
                        const FilterAround &around = {});
    PanelSettingsDialog(const CollectorData &collector, const SessionCountsSettings &settings,
                        QWidget *parent, const std::optional<mirante::PanelLook> &look = {},
                        const FilterAround &around = {});

    SessionFilter filter() const;
    // Of each kind.
    FilterSettings filterSettings() const;
    SessionListSettings settings() const;
    SessionCountsSettings countsSettings() const;
    std::optional<mirante::PanelLook> look() const;

private:
    enum class Kind { Filter, List, Counts };

    void build(const std::optional<mirante::PanelLook> &look);
    void addPages();
    // A tab that scrolls. Gives where its content goes.
    QVBoxLayout *addPage(const QString &name, const QString &title);
    // One with the choices in a part that scrolls, and a preview that always shows under them.
    void addViewWithPreview();
    FilterForm *addFilter(QVBoxLayout *column, FilterForm::Part part);
    void addView();
    void addListView(mirante::CardForm *form);
    void addCountsView(mirante::CardForm *form, QWidget *page);
    // What every kind has of the filter.
    template <typename Settings>
    void takeFilterInto(Settings &settings) const;
    void addColors();
    void addSorting(mirante::CardForm *form);
    // Its preview goes into `page`.
    void addLayout(mirante::CardForm *form, QWidget *page);
    // The choice of a layout, with this one chosen.
    void showLayouts(const QString &chosen);
    void showPreview(); // of the chosen one
    void showCountsPreview();
    void takeCountsViewInto(SessionCountsSettings &settings) const;
    QCheckBox *addSwitch(mirante::CardForm *form, const QString &text, const QString &name,
                         bool isOn);
    void addTime(const HoursCount &count);
    QSpinBox *addMinutes(int at, int most, const QString &name);
    void clearFilter();
    void markFilters();
    void fit();

    const CollectorData &m_collector;
    SessionLayouts *const m_layouts = nullptr; // of a session list
    const Kind m_kind;
    // As the tabs were filled: one for each kind, and the filter of any.
    const PanelFilter m_ownFilter;
    const SessionListSettings m_settings;
    const FilterSettings m_filterSettings;
    const SessionCountsSettings m_countsSettings;
    const QList<GroupLevel> m_offered;
    QTabWidget *m_pages = nullptr;
    mirante::PanelLookForm *m_lookForm = nullptr;
    QPushButton *m_clear = nullptr;
    FilterForm *m_statusFilter = nullptr;
    FilterForm *m_placeFilter = nullptr;
    FilterAroundParts *const m_around;
    QScrollArea *m_viewChoices = nullptr; // of a tab with a preview
    QWidget *m_viewFoot = nullptr;        // under them, with the preview
    GroupEditor *m_group = nullptr;
    QComboBox *m_order = nullptr;
    ChoiceBar *m_groupView = nullptr;
    QComboBox *m_countsView = nullptr;
    QCheckBox *m_centered = nullptr;
    CountsPreview *m_countsPreview = nullptr;
    QCheckBox *m_groupIcons = nullptr;
    QCheckBox *m_needsInputFirst = nullptr;
    QCheckBox *m_favoritesFirst = nullptr;
    QCheckBox *m_heldLast = nullptr;
    QComboBox *m_direction = nullptr; // of an order that can go both ways
    QComboBox *m_thenBy = nullptr;    // of the others, with its own direction
    QComboBox *m_thenDirection = nullptr;
    QComboBox *m_finished = nullptr;
    QComboBox *m_layout = nullptr;
    LayoutPreview *m_preview = nullptr;
    QComboBox *m_groupColoring = nullptr;
    mirante::ColorChooser *m_groupColor = nullptr;
    QList<std::pair<GroupLevel, QCheckBox *>> m_columns;
    QComboBox *m_counts = nullptr;
    QSpinBox *m_longestWait = nullptr;
    QCheckBox *m_background = nullptr;
    QComboBox *m_listed = nullptr;
    QSpinBox *m_least = nullptr;
};

} // namespace highraven
