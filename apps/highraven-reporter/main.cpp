#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "reporter/Commands.h"
#include "reporter/Reporter.h"
#include "secure/Tls.h"

#include <QCoreApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-reporter");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, QLatin1StringView(kReporterUsage)))
        return *code;

    const QCoreApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(program + QStringLiteral(": this system has no TLS that Qt can use"));
        return 1;
    }
    const AppPaths paths(options.dataFolder);
    if (options.rest != QStringList{QStringLiteral("run")})
        return runReporterCommand(program, paths, options.rest);
    Reporter reporter(paths, Reporter::systemOptions(paths, false));
    const InstanceLock::Result started = reporter.start();
    const int code = runResident(program, paths, started, reporter.errorString());
    reporter.stop();
    return code;
}
