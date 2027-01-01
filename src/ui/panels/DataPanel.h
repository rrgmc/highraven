#pragma once

#include "mirante/dashboard/panels/PanelType.h"
#include "protocol/SessionFilter.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/Texts.h"

#include <QList>
#include <QPointer>

#include <optional>

class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace highraven
{

class NoteBar;
class PanelSettingsDialog;
class RowListView;
class SessionWindows;
struct FilterAround;

// What the panels over sessions work with. One set for the whole program.
struct PanelServices {
    CollectorData &data;
    SessionWindows &windows;
};

// What the session list, the activity, the notifications and the hours have in common: a list, the
// button for the filter, a line that says when the data is not current, and a text in place of an
// empty list.
//
// The filter is the panel's own, or that of another one on the same dashboard (kFilterFromKey),
// which it then follows. That one can use the filter of a third. A panel whose filter comes from
// one that is gone, or at last from itself, goes by its own.
class DataPanel : public mirante::PanelWidget
{
    Q_OBJECT

public:
    DataPanel(const PanelServices &services, QWidget *parent);
    ~DataPanel() override;

    QWidget *headerWidget() override;
    void setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick) override;
    void setDashboardPanels(const QList<mirante::DashboardPanel> &panels) override;

    // What the panel lets in, whosever filter it is.
    PanelFilter panelFilter() const;

signals:
    // Of panelFilter(), for the panels that go by it.
    void filterChanged();

protected:
    // Once, from the constructor. The panel shows it.
    void setList(QWidget *list);
    // A place above the list.
    QVBoxLayout *top() const { return m_top; }

    CollectorData &collector() const { return m_services.data; }
    const PanelServices &services() const { return m_services; }

    // Opens the dialog of a panel with a filter and, beside the project, these columns to choose
    // from.
    void editFilter(const FilterSettings &settings, const QList<GroupLevel> &columns);
    // What was chosen in it: these settings, and the title and the color. Shows and saves them.
    void take(const PanelSettingsDialog &dialog, const QJsonObject &settings);
    // Of the settings: the panel's own filter, and kFilterFromKey.
    virtual PanelFilter ownFilter() const = 0;
    virtual QString filterFrom() const = 0;
    // Whether it can show hidden sessions.
    virtual bool knowsHidden() const { return false; }
    // What counts here of a filter over sessions.
    virtual SessionFilter partOf(const SessionFilter &filter) const { return filter; }
    // To call at the end of setSettings(): shows what the filter lets in, and tells the panels that
    // go by it.
    void takeFilter();
    // Null while the panel goes by its own.
    std::optional<PanelFilter> takenFilter() const;
    SessionFilter filter() const { return panelFilter().filter; }
    // For the dialog with the settings.
    FilterAround filterAround() const;
    // The dashboard's, unless the panel does without it, and the quick filters.
    SessionFilter outerFilter() const;
    // All of them together: what the panel shows.
    SessionFilter wholeFilter() const { return filter().narrowedBy(outerFilter()); }
    // The panel's in words, or empty without one.
    QString filterText(texts::ProjectNames projects = texts::ProjectNames::Short) const;
    QList<texts::FilterPart> filterParts() const; // the same, value by value
    bool isFiltered() const { return !filterText().isEmpty() || !outerFilter().isEmpty(); }
    // One of those around it changed: shows what they let in.
    virtual void applyFilter() = 0;
    // While hidden, a panel does no work.
    virtual void setActive(bool active) = 0;

    // What to say in place of an empty list. With no title, the empty list itself shows: a filter
    // that matches nothing is normal, and the filter's button shows that there is one.
    struct Message {
        QString title;
        QString text;
        bool isFiltered = false; // offers to change the filter
    };
    virtual Message emptyMessage() const = 0;
    Message noSessions() const; // for a panel with those of the board
    virtual bool isEmpty() const = 0;
    virtual bool isLoaded() const = 0;
    virtual QString error() const { return {}; }

    // To call when any of this changes.
    void updateState();

    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Other {
        QString id;
        QString name;
        QPointer<DataPanel> panel;
    };

    // The panel that the settings name. Null for none, and for one that is gone.
    const Other *chosen() const;
    // The panel whose own filter counts here: this one, or the last of those that go by each other.
    const DataPanel *filterPanel() const;
    // Whether the other one's filter comes from this one, by whatever way.
    bool isFollowedBy(const DataPanel *other) const;

    QString note() const; // for the line above the list
    QString filterToolTip() const;
    // For an empty list, when the quick filters have emptied a panel without a filter of its own.
    Message filteredAway() const;

    PanelServices m_services;
    SessionFilter m_dashboardFilter;
    SessionFilter m_quickFilter;
    QList<Other> m_others; // on the same dashboard
    QPointer<DataPanel> m_followed;
    PanelFilter m_toldFilter; // with the last filterChanged()
    const DataPanel *m_toldPanel = nullptr;
    QPointer<QToolButton> m_filterButton;
    NoteBar *m_note = nullptr;
    QVBoxLayout *m_top = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_list = nullptr;
    QWidget *m_message = nullptr;
    QString m_shownMessage;
};

} // namespace highraven
