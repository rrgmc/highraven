#pragma once

#include "platform/core/AppPaths.h"

#include <QMainWindow>

#include <memory>

namespace highraven
{

class CollectorData;
class DashboardStore;
class LockState;
class PanelRegistry;

// The main window: a row of tabs over the current dashboard (docs/design.md, "Dashboards"). It
// holds the dashboards, and the windows that were detached from it.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // Reads the dashboards, or makes the first one. The registry and the data must outlive the
    // window. Without data there is no button for the collector.
    MainWindow(const AppPaths &paths, const PanelRegistry &registry, CollectorData *data = nullptr,
               QWidget *parent = nullptr);
    ~MainWindow() override;

    // Shows the window where it was, and the detached ones. At the start of the program.
    void start();
    // For a second start of the program, or a clicked notification.
    void showInFront();
    // Writes everything now: the program is about to end, with no window closing first.
    void save();

    DashboardStore &store() const;
    LockState &locks() const;
    // Quit and About, for the menu bar that the other windows have on macOS.
    QList<QAction *> appActions() const;

    // The commands of the tabs. An unknown ID does nothing.
    void newDashboard();
    void newStandardDashboard();           // with the panels of the first start
    void openDashboard(const QString &id); // brings its tab or its window to the front
    void closeTab(const QString &id);      // the dashboard stays
    void detach(const QString &id);
    void putBack(const QString &id);
    void showDashboards(); // the list of all of them

    QString current() const;
    QStringList openTabs() const;
    QStringList detached() const;

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
