#include "mirante/look/AppStyle.h"
#include "platform/channel/SharedIcon.h"
#include "platform/channel/TakeOver.h"
#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "platform/gui/GuiApplication.h"
#include "secure/Tls.h"
#include "tray/MenuHost.h"
#include "tray/OwnCollector.h"
#include "tray/WatcherTray.h"
#include "watcher/Watcher.h"

#include <QApplication>
#include <QSessionManager>

#include <utility>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-collector-tray");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program))
        return *code;

    const QApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(program + QStringLiteral(": this system has no TLS that Qt can use"));
        return 1;
    }
    const AppPaths paths(options.dataFolder);
    setUpGuiApplication(paths, App::Watcher);
    QApplication::setStyle(new mirante::AppStyle); // as the UI has it
    QApplication::setQuitOnLastWindowClosed(false);
    Watcher watcher(paths, Watcher::systemOptions(paths, true));
    const InstanceLock::Result started =
        startOrTakeOver(paths, App::Watcher, [&watcher] { return watcher.start(); });
    // The one app: it starts this computer's collector, unless its role is Off. A headless
    // Watcher starts none, so it comes only with the lock (docs/one-app.md).
    std::unique_ptr<OwnCollector> collector;
    std::unique_ptr<IconHost> host; // goes after the icon, and before Watcher
    std::unique_ptr<Tray> tray;
    std::unique_ptr<MenuHost> menu;
    if (started == InstanceLock::Result::Taken) {
        collector = std::make_unique<OwnCollector>(paths, OwnCollector::Options());
        // The UI of this computer puts its menu into this icon, and shows none itself.
        host = std::make_unique<IconHost>(watcher.channel());
        Tray::Program icon = watcherTray(watcher, paths, collector.get());
        // The UI's menu bar has the same menu, also where no icon shows.
        menu = std::make_unique<MenuHost>(watcher.channel(), icon);
        icon.host = host.get();
        tray = std::make_unique<Tray>(std::move(icon), systemTray(), Tray::Timing());
        // On Windows nothing else tells the collector of a sign-out. On macOS a quit comes this
        // way too, so it asks nothing here.
        QObject::connect(&application, &QGuiApplication::commitDataRequest, collector.get(),
                         [&collector](QSessionManager &) { collector->sessionEnds(); });
    }
    // At a sign-out Windows ends the program as soon as this signal has been handled.
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &watcher, [&] {
        menu.reset();
        tray.reset();
        if (collector)
            collector->stopNow();
        watcher.stop();
    });
    return runResident(program, paths, started, watcher.errorString());
}
