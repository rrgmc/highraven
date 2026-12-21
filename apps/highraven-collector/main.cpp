#include "collector/CategoryCommands.h"
#include "collector/Collector.h"
#include "collector/MachineCommands.h"
#include "collector/ServiceCommand.h"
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
    Collector collector(paths, Collector::systemOptions(paths));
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

// The service has files of its own, so the commands without "service" do not reach it.
int withHint(int code, const AppPaths &paths)
{
    if (code != 0 && isServiceRunning(paths))
        printErrorLine(u"The collector of this computer runs as a Windows service: say \"service\" "
                       "before the command, such as \"service status\""_s);
    return code;
}

} // namespace

int main(int argc, char *argv[])
{
    const QString program = u"highraven-collector"_s;
    const QString usage =
        u"run|stop|status|pair|machines [remove|allow-secondary|deny-secondary <number or name>]|"
        "step-down <number or name> [secondary|off|refuse]|"_s +
        QLatin1StringView(kCategoryUsage) + u"|autostart on|off|status|service <command>"_s;
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, usage))
        return *code;
    const QString command = options.rest.value(0);
    const qsizetype count = options.rest.size();
    const auto change = machineChangeOf(options.rest.value(1));
    const bool changes = count == 3 && command == "machines"_L1 && change;
    const bool stepsDown = command == "step-down"_L1 &&
                           (count == 2 || (count == 3 && isStepDownAnswer(options.rest.at(2))));
    const bool categories = isCategoryCommand(options.rest);
    const bool autostart = command == "autostart"_L1;
    const bool service = command == "service"_L1;
    const QStringList commands{u"run"_s, u"stop"_s, u"status"_s, u"pair"_s, u"machines"_s};
    if (!changes && !stepsDown && !categories && !autostart && !service &&
        (count != 1 || !commands.contains(command)))
        return wrongUsage(program, u"expected a command"_s, usage);

    const QCoreApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(u"this system has no TLS that Qt can use"_s);
        return 1;
    }
    const AppPaths paths(options.dataFolder);
    // Only the app of 0.4.0 had an entry, which "off" takes away: the one app starts the collector
    // now, as its role says (docs/one-app.md).
    if (autostart && options.rest.value(1) == "on"_L1) {
        printErrorLine(program + u": the collector starts with High Raven Reporter: choose Primary "
                                 "on the page Collector of its settings"_s);
        return 1;
    }
    if (autostart)
        return runAutostartCommand(program, paths, App::Collector, options.rest,
                                   systemAutostart(paths, App::Collector).get());
    if (service)
        return runServiceCommand(program, paths, options.rest);
    if (changes)
        return withHint(changeMachine(paths, *change, options.rest.at(2)), paths);
    if (stepsDown)
        return withHint(stepDown(paths, options.rest.at(1), options.rest.value(2)), paths);
    if (categories)
        return withHint(runCategoryCommand(paths, options.rest), paths);
    if (command == "stop"_L1)
        return stop(program, paths);
    if (command == "status"_L1)
        return withHint(printCollectorStatus(paths), paths);
    if (command == "pair"_L1)
        return withHint(pairAMachine(paths), paths);
    if (command == "machines"_L1)
        return withHint(printMachines(paths), paths);
    return withHint(run(program, paths), paths);
}
