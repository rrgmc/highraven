#include "platform/channel/TakeOver.h"
#include "platform/core/Autostart.h"
#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "platform/gui/GuiApplication.h"
#include "reporter/Reporter.h"
#include "secure/Tls.h"
#include "tray/OwnCollector.h"
#include "tray/ReporterTray.h"

#include <QApplication>
#include <QSessionManager>

#include <utility>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-reporter-tray");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program))
        return *code;

    const QApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(program + QStringLiteral(": this system has no TLS that Qt can use"));
        return 1;
    }
    const AppPaths paths(options.dataFolder);
    setUpGuiApplication(paths, App::Reporter);
    QApplication::setQuitOnLastWindowClosed(false);
    Reporter reporter(paths, Reporter::systemOptions(paths, true));
    const InstanceLock::Result started =
        startOrTakeOver(paths, App::Reporter, [&reporter] { return reporter.start(); });
    // The one app: it starts this computer's collector, unless its role is Off. A headless
    // Reporter starts none, so it comes only with the lock (docs/one-app.md).
    std::unique_ptr<OwnCollector> collector;
    std::unique_ptr<Tray> tray;
    if (started == InstanceLock::Result::Taken) {
        OwnCollector::Options own;
        // For a collector that started at sign-in before: the app starts it now.
        own.appToSignIn = [&reporter](QString *error) {
            const Autostart *entry = reporter.autostart();
            return !entry || entry->state() != Autostart::State::Off ||
                   reporter.setAutostart(true, error);
        };
        collector = std::make_unique<OwnCollector>(paths, std::move(own));
        tray = std::make_unique<Tray>(reporterTray(reporter, paths, collector.get()), systemTray(),
                                      Tray::Timing());
        // On Windows nothing else tells the collector of a sign-out. On macOS a quit comes this
        // way too, so it asks nothing here.
        QObject::connect(&application, &QGuiApplication::commitDataRequest, collector.get(),
                         [&collector](QSessionManager &) { collector->sessionEnds(); });
    }
    // At a sign-out Windows ends the program as soon as this signal has been handled.
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &reporter, [&] {
        tray.reset();
        if (collector)
            collector->stopNow();
        reporter.stop();
    });
    return runResident(program, paths, started, reporter.errorString());
}
