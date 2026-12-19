#include "collector/Collector.h"
#include "platform/channel/TakeOver.h"
#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "platform/gui/GuiApplication.h"
#include "secure/Tls.h"
#include "tray/CollectorTray.h"

#include <QApplication>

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
    setUpGuiApplication(paths, App::Collector);
    QApplication::setQuitOnLastWindowClosed(false);
    auto collector = std::make_unique<Collector>(paths, Collector::systemOptions(paths, true));
    const InstanceLock::Result started =
        startOrTakeOver(paths, App::Collector, [&collector] { return collector->start(); });
    std::unique_ptr<Tray> tray;
    if (started == InstanceLock::Result::Taken)
        tray =
            std::make_unique<Tray>(collectorTray(*collector, paths), systemTray(), Tray::Timing());
    // At a sign-out Windows ends the program as soon as this signal has been handled.
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &application, [&] {
        tray.reset();
        collector.reset();
    });
    return runResident(program, paths, started, collector->errorString());
}
