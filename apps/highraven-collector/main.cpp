#include "collector/Collector.h"
#include "collector/MachineCommands.h"
#include "collector/StatusCommand.h"
#include "platform/channel/AutostartCommand.h"
#include "platform/channel/StopProgram.h"
#include "platform/core/Console.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "secure/Tls.h"

#include <QCoreApplication>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

int run(const QString &program, const AppPaths &paths)
{
    Collector collector(paths, Collector::systemOptions(paths, false));
    const InstanceLock::Result started = collector.start();
    if (started == InstanceLock::Result::Taken)
        printLine(u"%1: listening at %2"_s.arg(program, collector.place()));
    return runResident(program, paths, started, collector.errorString());
}

int stop(const QString &program, const AppPaths &paths)
{
    const bool runs = isProgramRunning(paths, App::Collector);
    if (QString error; !stopProgram(paths, App::Collector, &error)) {
        printErrorLine(program + u": "_s + error);
        return 1;
    }
    printLine(runs ? u"stopped"_s : u"not running"_s);
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    const QString program = u"highraven-collector"_s;
    const QString usage =
        u"run|stop|status|pair|machines [remove <number or name>]|autostart on|off|status"_s;
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, usage))
        return *code;
    const QString command = options.rest.value(0);
    const qsizetype count = options.rest.size();
    const bool removes =
        count == 3 && command == "machines"_L1 && options.rest.at(1) == "remove"_L1;
    const bool autostart = command == "autostart"_L1;
    const QStringList commands{u"run"_s, u"stop"_s, u"status"_s, u"pair"_s, u"machines"_s};
    if (!removes && !autostart && (count != 1 || !commands.contains(command)))
        return wrongUsage(program, u"expected a command"_s, usage);

    const QCoreApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(u"this system has no TLS that Qt can use"_s);
        return 1;
    }
    const AppPaths paths(options.dataFolder);
    if (autostart)
        return runAutostartCommand(program, paths, App::Collector, options.rest,
                                   systemAutostart(paths, App::Collector).get());
    if (removes)
        return removeMachine(paths, options.rest.at(2));
    if (command == "stop"_L1)
        return stop(program, paths);
    if (command == "status"_L1)
        return printCollectorStatus(paths);
    if (command == "pair"_L1)
        return pairAMachine(paths);
    if (command == "machines"_L1)
        return printMachines(paths);
    return run(program, paths);
}
