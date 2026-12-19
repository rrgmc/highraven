#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "platform/gui/GuiApplication.h"
#include "reporter/Reporter.h"
#include "secure/Tls.h"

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
    Reporter reporter(paths);
    const InstanceLock::Result started = reporter.start();
    const int code = runResident(program, paths, started, reporter.errorString());
    reporter.stop();
    return code;
}
