#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "secure/Tls.h"
#include "watcher/Commands.h"
#include "watcher/Watcher.h"

#include <QCoreApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-reporter");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, QLatin1StringView(kWatcherUsage)))
        return *code;

    const QCoreApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(program + QStringLiteral(": this system has no TLS that Qt can use"));
        return 1;
    }
    const AppPaths paths(options.dataFolder);
    if (options.rest != QStringList{QStringLiteral("run")})
        return runWatcherCommand(program, paths, options.rest);
    Watcher watcher(paths, Watcher::systemOptions(paths, false));
    const InstanceLock::Result started = watcher.start();
    const int code = runResident(program, paths, started, watcher.errorString());
    watcher.stop();
    return code;
}
