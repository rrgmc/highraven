#include "collector/Collector.h"
#include "collector/StatusCommand.h"
#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"

#include <QCoreApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-collector");
    const QString usage = QStringLiteral("run|status");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, usage))
        return *code;
    const QString command = options.rest.size() == 1 ? options.rest.first() : QString();
    if (command != QLatin1String("run") && command != QLatin1String("status"))
        return wrongUsage(program, QStringLiteral("expected a command"), usage);

    const QCoreApplication application(argc, argv);
    const AppPaths paths(options.dataFolder);
    if (command == QLatin1String("status"))
        return printCollectorStatus(paths);
    Collector collector(paths);
    const InstanceLock::Result started = collector.start();
    if (started == InstanceLock::Result::Taken)
        printLine(QStringLiteral("%1: listening at %2").arg(program, collector.address()));
    return runResident(program, paths, started, collector.errorString());
}
