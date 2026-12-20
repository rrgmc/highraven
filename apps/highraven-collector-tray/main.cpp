#include "collector/Collector.h"
#include "collector/ServiceCommand.h"
#include "platform/channel/TakeOver.h"
#include "platform/core/Console.h"
#include "platform/core/DetachedStart.h"
#include "platform/core/Programs.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "platform/core/SystemChanges.h"
#include "platform/gui/GuiApplication.h"
#include "secure/Tls.h"
#include "tray/CollectorTray.h"

#include <QApplication>
#include <QMessageBox>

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
    // Otherwise it would end without a word, since the service has the port.
    if (started == InstanceLock::Result::Failed && maySetUpSystem(paths) && isServiceRunning(paths))
        QMessageBox::information(
            nullptr, paths.titled(QStringLiteral("High Raven Collector")),
            QStringLiteral("The collector of this computer runs as a Windows service already, so "
                           "this one is not needed. If it starts when you sign in, turn that off "
                           "under Startup apps in Task Manager."));
    std::unique_ptr<Tray> tray;
    if (started == InstanceLock::Result::Taken)
        tray =
            std::make_unique<Tray>(collectorTray(*collector, paths), systemTray(), Tray::Timing());
    // From its settings, for a new port or name.
    bool startsAgain = false;
    QObject::connect(collector.get(), &Collector::restartWanted, &application, [&startsAgain] {
        startsAgain = true;
        QCoreApplication::quit();
    });
    // At a sign-out Windows ends the program as soon as this signal has been handled.
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &application, [&] {
        tray.reset();
        collector.reset(); // with its lock and its port, which the next one needs
        if (QString error; startsAgain && !startDetached(trayProgram(App::Collector),
                                                         paths.arguments(), paths.root(), &error))
            qWarning("cannot start again: %s", qPrintable(error));
    });
    return runResident(program, paths, started, collector->errorString());
}
