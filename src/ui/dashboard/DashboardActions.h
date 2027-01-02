#pragma once

#include "mirante/dashboard/DashboardPage.h"

#include <QObject>
#include <QPointer>

class QAction;
class QMenu;
class QToolButton;

namespace mirante
{
class EditBar;
} // namespace mirante

namespace highraven
{

class CollectorData;

// The commands on the dashboard that a window shows, for its menus and for its row of buttons. The
// main window and every detached one has a set of its own, so a key acts in the window that has it.
class DashboardActions : public QObject
{
    Q_OBJECT

public:
    // `data` is for the buttons of the collector and the notifications, and for the filter. A
    // window without it, null, has none of them.
    DashboardActions(const mirante::DashboardServices &services, CollectorData *data,
                     QWidget *window);

    // Null while the window shows no dashboard.
    void setPage(mirante::DashboardPage *page);
    mirante::DashboardPage *page() const { return m_page; }

    // Undo and Redo.
    void fillEditMenu(QMenu *menu) const;
    // What acts on the layout and the panels.
    void fillDashboardMenu(QMenu *menu) const;
    // "Dashboard Filter...". Not shown without a collector.
    QAction *filter() const { return m_filter; }
    // "Edit Dashboard...", "Duplicate Dashboard" and "Export...".
    QAction *details() const { return m_details; }
    QAction *duplicate() const { return m_duplicate; }
    QAction *exportFile() const { return m_export; }

    // The buttons for the end of the tool row: the collector, the last notifications, the
    // dashboard's filter, and the pencil that turns editing on and off.
    QWidget *makeButtons(QWidget *parent);
    // For the place above the dashboard. Shown while its layout is being edited.
    QWidget *makeEditBar(QWidget *parent);

signals:
    // The main window makes the copy, as it shows it.
    void duplicateRequested(const QString &dashboard);

private:
    QAction *add(const QString &text, const QKeySequence &key, void (DashboardActions::*command)());
    void update();
    bool hasHiddenTitleBars() const; // the dashboard, while it is not being edited

    void toggleEditing();
    void chooseNewPanel();
    void undo();
    void redo();
    void toggleMaximized();
    void toggleHiddenTitleBars();
    void editDetails();
    void requestDuplicate();
    void editFilter();
    void exportToFile();

    mirante::DashboardServices m_services;
    CollectorData *m_data = nullptr;
    QWidget *m_window = nullptr;
    QPointer<mirante::DashboardPage> m_page;

    QAction *m_edit = nullptr;
    QAction *m_addPanel = nullptr;
    QAction *m_undo = nullptr;
    QAction *m_redo = nullptr;
    QAction *m_maximize = nullptr;
    QAction *m_titleBars = nullptr;
    QAction *m_filter = nullptr;
    QAction *m_details = nullptr;
    QAction *m_duplicate = nullptr;
    QAction *m_export = nullptr;
    QMenu *m_layouts = nullptr;
    mirante::EditBar *m_editBar = nullptr;
    QToolButton *m_addButton = nullptr;
};

} // namespace highraven
