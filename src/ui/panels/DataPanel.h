#pragma once

#include "protocol/SessionFilter.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Texts.h"
#include "ui/panels/PanelType.h"

#include <QPointer>

class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace highraven
{

class NoteBar;
class PanelSettingsDialog;
class RowListView;
class SessionWindows;
struct FilterSettings;
enum class GroupLevel;

// What the panels over sessions work with. One set for the whole program.
struct PanelServices {
    CollectorData &data;
    SessionWindows &windows;
};

// What the session list, the activity, the notifications and the hours have in common: a list, the
// button for the filter, a line that says when the data is not current, and a text in place of an
// empty list.
class DataPanel : public PanelWidget
{
    Q_OBJECT

public:
    DataPanel(const PanelServices &services, QWidget *parent);
    ~DataPanel() override;

    QWidget *headerWidget() override;
    void setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick) override;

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
    // What was chosen in it: these settings, and the title and the colour. Shows and saves them.
    void take(const PanelSettingsDialog &dialog, const QJsonObject &settings);
    virtual SessionFilter filter() const = 0; // the panel's own
    virtual bool usesDashboardFilter() const = 0;
    // The dashboard's, unless the panel does without it, and the quick filters.
    SessionFilter outerFilter() const;
    // All of them together: what the panel shows.
    SessionFilter wholeFilter() const { return filter().narrowedBy(outerFilter()); }
    // The panel's own in words, or empty without one.
    virtual QString filterText() const { return texts::filter(filter(), collector().attention()); }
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
    virtual bool isEmpty() const = 0;
    virtual bool isLoaded() const = 0;
    virtual QString error() const { return {}; }

    // To call when any of this changes.
    void updateState();

    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    QString note() const; // for the line above the list
    QString filterToolTip() const;
    // For an empty list, when the quick filters have emptied a panel without a filter of its own.
    Message filteredAway() const;

    PanelServices m_services;
    SessionFilter m_dashboardFilter;
    SessionFilter m_quickFilter;
    QPointer<QToolButton> m_filterButton;
    NoteBar *m_note = nullptr;
    QVBoxLayout *m_top = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_list = nullptr;
    QWidget *m_message = nullptr;
    QString m_shownMessage;
};

} // namespace highraven
