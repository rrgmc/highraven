#include "collector/Collector.h"
#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"

#include <QCoreApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-collector");
    const QString usage = QStringLiteral("run");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, usage))
        return *code;
    if (options.rest != QStringList{QStringLiteral("run")})
        return wrongUsage(program, QStringLiteral("expected a command"), usage);

    const QCoreApplication application(argc, argv);
    const AppPaths paths(options.dataFolder);
    Collector collector(paths);
    const InstanceLock::Result started = collector.start();
    return runResident(program, paths, started, collector.errorString());
}
