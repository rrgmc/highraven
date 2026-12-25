#include "dialogs/AppStyle.h"
#include "platform/channel/SharedIcon.h"
#include "platform/channel/TakeOver.h"
#include "platform/core/Autostart.h"
#include "platform/core/Console.h"
#include "platform/core/OldNames.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "platform/gui/GuiApplication.h"
#include "secure/Tls.h"
#include "tray/OwnCollector.h"
#include "tray/WatcherTray.h"
#include "watcher/Watcher.h"

#include <QApplication>
#include <QMessageBox>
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
    if (QString error; !moveOldFolders(paths, &error)) {
        printErrorLine(program + QStringLiteral(": ") + error);
        QMessageBox::critical(nullptr, paths.titled(QStringLiteral("High Raven Collector")), error);
        return 1;
    }
    setUpGuiApplication(paths, App::Watcher);
    QApplication::setStyle(new AppStyle); // as the UI has it
    QApplication::setQuitOnLastWindowClosed(false);
    Watcher watcher(paths, Watcher::systemOptions(paths, true));
    const InstanceLock::Result started =
        startOrTakeOver(paths, App::Watcher, [&watcher] { return watcher.start(); });
    // The one app: it starts this computer's collector, unless its role is Off. A headless
    // Watcher starts none, so it comes only with the lock (docs/one-app.md).
    std::unique_ptr<OwnCollector> collector;
    std::unique_ptr<IconHost> host; // goes after the icon, and before Watcher
    std::unique_ptr<Tray> tray;
    if (started == InstanceLock::Result::Taken) {
        OwnCollector::Options own;
        // For a collector that started at sign-in before: the app starts it now.
        own.appToSignIn = [&watcher](QString *error) {
            const Autostart *entry = watcher.autostart();
            return !entry || entry->state() == Autostart::State::On ||
                   entry->state() == Autostart::State::Refused || watcher.setAutostart(true, error);
        };
        collector = std::make_unique<OwnCollector>(paths, std::move(own));
        watcher.takeOldSignIn(); // after the first start, which looks at the entry too
        // The UI of this computer puts its menu into this icon, and shows none itself.
        host = std::make_unique<IconHost>(watcher.channel());
        Tray::Program icon = watcherTray(watcher, paths, collector.get());
        icon.host = host.get();
        tray = std::make_unique<Tray>(std::move(icon), systemTray(), Tray::Timing());
        // On Windows nothing else tells the collector of a sign-out. On macOS a quit comes this
        // way too, so it asks nothing here.
        QObject::connect(&application, &QGuiApplication::commitDataRequest, collector.get(),
                         [&collector](QSessionManager &) { collector->sessionEnds(); });
    }
    // At a sign-out Windows ends the program as soon as this signal has been handled.
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &watcher, [&] {
        tray.reset();
        if (collector)
            collector->stopNow();
        watcher.stop();
    });
    return runResident(program, paths, started, watcher.errorString());
}
