#include "headless/CollectorProgram.h"
#include "platform/core/AppPaths.h"
#include "platform/core/Console.h"
#include "platform/core/StartOptions.h"
#include "secure/Tls.h"

#include <QCoreApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-collector");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, collectorProgramUsage()))
        return *code;
    // Before anything is started for it.
    if (options.rest.isEmpty())
        return wrongUsage(program, QStringLiteral("expected a command"), collectorProgramUsage());

    const QCoreApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(program + QStringLiteral(": this system has no TLS that Qt can use"));
        return 1;
    }
    return runCollectorProgram(program, AppPaths(options.dataFolder), options.rest);
}
