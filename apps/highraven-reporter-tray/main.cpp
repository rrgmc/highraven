#include "platform/channel/TakeOver.h"
#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "platform/gui/GuiApplication.h"
#include "reporter/Reporter.h"
#include "secure/Tls.h"
#include "tray/ReporterTray.h"

#include <QApplication>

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
    std::unique_ptr<Tray> tray;
    if (started == InstanceLock::Result::Taken)
        tray = std::make_unique<Tray>(reporterTray(reporter, paths), systemTray(), Tray::Timing());
    // At a sign-out Windows ends the program as soon as this signal has been handled.
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &reporter, [&] {
        tray.reset();
        reporter.stop();
    });
    return runResident(program, paths, started, reporter.errorString());
}
