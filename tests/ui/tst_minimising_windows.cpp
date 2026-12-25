#include "../platform_gui/FakeHotkey.h"
#include "../tray/FakeTrayPlace.h"
#include "FakePanels.h"
#include "platform/core/Autostart.h"
#include "support/Wait.h"
#include "ui/MainWindow.h"
#include "ui/UiSettings.h"
#include "ui/panels/PanelRegistry.h"

#include <QDialog>
#include <QTemporaryDir>

#include <windows.h>

using namespace highraven;

namespace
{

class Window : public MainWindow
{
public:
    using MainWindow::MainWindow;

    // What Windows sends when the user minimises the window, before it does so. Whether the window
    // took it: otherwise Windows goes on and minimises it.
    bool takes(WPARAM command, UINT kind = WM_SYSCOMMAND)
    {
        MSG message{};
        message.message = kind;
        message.wParam = command;
        qintptr result = 1;
        return nativeEvent("windows_generic_MSG", &message, &result) && result == 0;
    }
};

} // namespace

// Hidden while Windows still draws it shrinking, a window can leave that picture on the screen. So
// the window hides instead of being minimised (docs/platforms.md).
class MinimisingTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        registry = std::make_unique<PanelRegistry>();
        for (const char *type : {"sessions", "activity", "notifications", "hours"})
            registry->add(std::make_unique<FakePanelType>(type));
        place.isThere = true;
    }

    void cleanup()
    {
        window.reset();
        registry.reset();
    }

    void onlyThisCommand()
    {
        start({.closeToTray = false, .minimiseToTray = true});
        QVERIFY(!window->takes(SC_MAXIMIZE));
        QVERIFY(!window->takes(SC_CLOSE));
        QVERIFY(!window->takes(SC_MINIMIZE, WM_COMMAND));
        QVERIFY(window->isVisible());
        QVERIFY(window->takes(SC_MINIMIZE | 2)); // the system's own bits
        QVERIFY(!window->isVisible());
    }

    void hidesWithoutBeingMinimised()
    {
        start({.closeToTray = false, .minimiseToTray = true});
        window->showMaximized();
        QVERIFY(window->takes(SC_MINIMIZE));
        QVERIFY(!window->isVisible());
        QVERIFY(!window->isMinimized());
        emit place.icon->triggered();
        QVERIFY(window->isVisible());
        QVERIFY(window->isMaximized());
    }

    void minimisesWhenItMayNotHide()
    {
        start({.closeToTray = true}); // the icon is there for something else
        QVERIFY(!window->takes(SC_MINIMIZE));
        QVERIFY(window->isVisible());

        place.isThere = false;
        start({.closeToTray = false, .minimiseToTray = true});
        QVERIFY(!window->takes(SC_MINIMIZE));
        QVERIFY(window->isVisible());
    }

    void aDialogStays()
    {
        start({.closeToTray = false, .minimiseToTray = true});
        QDialog dialog(window.get());
        dialog.setModal(true);
        dialog.show();
        QVERIFY(!window->takes(SC_MINIMIZE));
        QVERIFY(window->isVisible());
        dialog.close();
        QVERIFY(window->takes(SC_MINIMIZE));
    }

private:
    void start(const UiSettings &settings)
    {
        window.reset();
        QVERIFY(settings.save(folder->filePath("ui/config.json")));
        window = std::make_unique<Window>(AppPaths(folder->path()), *registry);
        window->useTray(place.place(), keys.hotkey(), nextKeys.hotkey());
        window->start();
        QVERIFY(highraven::testing::waitForWindowExposed(window.get()));
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<PanelRegistry> registry;
    testing::FakeTrayPlace place;
    testing::FakeHotkeys keys;
    testing::FakeHotkeys nextKeys;
    std::unique_ptr<Window> window;
};

QTEST_MAIN(MinimisingTest)
#include "tst_minimising_windows.moc"
