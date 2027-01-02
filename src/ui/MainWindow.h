#pragma once

#include "platform/core/AppPaths.h"

#include "platform/gui/TrayIcon.h"
#include "tray/Tray.h"

#include <QMainWindow>

#include <memory>

namespace mirante
{
class DashboardDisplay;
class DashboardStore;
class LockState;
class PanelRegistry;
} // namespace mirante

namespace highraven
{

class Autostart;
class CollectorData;
class GlobalHotkey;
class Notices;
class PageTabs;

// The main window: a row of tabs over the current dashboard (docs/design.md, "Dashboards"). It
// holds the dashboards, and the windows that were detached from it.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // Reads the dashboards, or makes the first one. The registry and the data must outlive the
    // window. Without data there is no button for the collector.
    MainWindow(const AppPaths &paths, const mirante::PanelRegistry &registry,
               CollectorData *data = nullptr, QWidget *parent = nullptr);
    ~MainWindow() override;

    // Lets the app hide, as the user's settings say (docs/design.md, "Hiding to the tray"), and
    // start at sign-in when `autostart` is given. `notices` are what it has switches for, and must
    // outlive the window. Before start(). Without it there is nothing to set.
    void useTray(TrayPlace place, std::unique_ptr<GlobalHotkey> key,
                 std::unique_ptr<GlobalHotkey> nextKey, std::unique_ptr<Autostart> autostart = {},
                 Notices *notices = nullptr, const Tray::Timing &timing = {});
    // Shows the window where it was, and the detached ones. At the start of the program. With
    // `hidden`, stays in the tray until called when the tray is in use.
    void start(bool hidden = false);
    // For a second start of the program, or a click on the icon. What hid with it comes back too.
    void showInFront();
    // Hides every window of the app, or only minimizes this one while there is no icon to hide to.
    void hideApp();
    // The key: hides the app when the user works in it, and shows it otherwise.
    void toggleApp();
    // Goes to the row of the session in a session list: of the current dashboard, or else of one in
    // a window of its own. It never goes to another tab. False when none of these lists has it, and
    // then nothing changes.
    bool selectSession(const QString &session);
    // Writes everything now: the program is about to end, with no window closing first.
    void save();

    mirante::DashboardStore &store() const;
    mirante::LockState &locks() const;
    mirante::DashboardDisplay &display() const;
    // The tabs after those of the dashboards.
    PageTabs &pageTabs() const;
    // Quit and About, for the menu bar that the other windows have on macOS.
    QList<QAction *> appActions() const;

    // The commands of the tabs. An unknown ID does nothing.
    void newDashboard();
    void newStandardDashboard();                // with the panels of the first start
    void duplicateDashboard(const QString &id); // opens the copy, in a tab beside it
    void openDashboard(const QString &id);      // brings its tab or its window to the front
    void closeTab(const QString &id);           // the dashboard stays
    void detach(const QString &id);
    void putBack(const QString &id);
    void showDashboards(); // the list of all of them
    void showSettings();
    void showSessionLayouts(); // the window for them; nothing without a collector's data

    // Whether the user wants to hear of newer versions. After useTray().
    bool checksForUpdates() const;

    QString current() const; // empty while a page is shown, or nothing
    QStringList openTabs() const;
    QStringList detached() const;

signals:
    void checkForUpdatesRequested(); // Help > Check for Updates...
    void changelogRequested();       // Help > Changelog...
    // The other key: to the next session that needs the user.
    void nextWanted();

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    bool event(QEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
