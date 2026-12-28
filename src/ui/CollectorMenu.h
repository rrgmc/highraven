#pragma once

#include "platform/core/AppPaths.h"

#include <QMenu>

#include <chrono>

class QLocalSocket;

namespace highraven
{

struct SharedMenu;

// "Collector" in the menu bar: the menu of the collector's app of this computer, which gives it
// whenever this one opens, and does what is clicked (tray/MenuHost.h). Nothing here knows what the
// entries are.
class CollectorMenu : public QMenu
{
    Q_OBJECT

public:
    // How long the opening menu waits for the app. What comes later goes into the open menu.
    static constexpr std::chrono::milliseconds kLookTime{200};

    explicit CollectorMenu(const AppPaths &paths, QWidget *parent = nullptr,
                           std::chrono::milliseconds lookTime = kLookTime);
    ~CollectorMenu() override;

    // Opens the settings of that app with this page in front. False when the app does not run.
    static bool openSettings(const AppPaths &paths, const QString &page, QObject *parent);

private:
    void look();
    void read();
    void stopLooking();
    void showMenu(const SharedMenu &menu);
    void showNoApp();
    void showLine(const QString &text);
    void run(int id, bool on);

    const AppPaths m_paths;
    const std::chrono::milliseconds m_lookTime;
    QLocalSocket *m_looking = nullptr; // until the menu is here
};

} // namespace highraven
