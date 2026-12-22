#pragma once

#include "protocol/SessionFilter.h"
#include "ui/data/CollectorData.h"
#include "ui/panels/PanelType.h"

#include <QPointer>

class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace highraven
{

class NoteBar;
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
    void addMenuActions(QMenu *menu) override;
    void setSaved(const QJsonObject &settings) override;
    void setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick) override;

protected:
    // Once, from the constructor. The panel shows it.
    void setList(RowListView *list);
    // A place above the list.
    QVBoxLayout *top() const { return m_top; }

    CollectorData &collector() const { return m_services.data; }
    const PanelServices &services() const { return m_services; }

    // Opens the form, and takes what it says.
    virtual void editSettings() = 0;
    // The same for a panel with a filter and, beside the project, these columns to choose from.
    void editFilter(FilterSettings settings, const QList<GroupLevel> &columns);
    virtual SessionFilter filter() const = 0; // the panel's own
    virtual bool usesDashboardFilter() const = 0;
    // The dashboard's, unless the panel does without it, and the quick filters.
    SessionFilter outerFilter() const;
    // All of them together: what the panel shows.
    SessionFilter wholeFilter() const { return filter().narrowedBy(outerFilter()); }
    // One of those around it changed: shows what they let in.
    virtual void applyFilter() = 0;
    // Whether what it shows is what is saved.
    virtual bool isSaved() const = 0;
    enum class Keep { UntilTheEnd, Saved };
    // What the user chose: shows it, and saves it if asked to.
    void change(const QJsonObject &settings, Keep keep = Keep::UntilTheEnd);
    // The commands that save what it shows, and go back to what is saved.
    void addSaveActions(QMenu *menu);
    // While hidden, a panel does no work.
    virtual void setActive(bool active) = 0;

    // What to say in place of an empty list. With no title, the empty list itself shows: a filter
    // that matches nothing is normal, and the header already names it.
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
