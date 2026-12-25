#include "headless/CollectorProgram.h"

#include "collector/CategoryCommands.h"
#include "collector/Collector.h"
#include "collector/MachineCommands.h"
#include "collector/ServiceCommand.h"
#include "collector/StatusCommand.h"
#include "headless/CollectorParts.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/StopProgram.h"
#include "platform/core/Autostart.h"
#include "platform/core/Console.h"
#include "platform/core/DetachedStart.h"
#include "platform/core/OldNames.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/Programs.h"
#include "platform/core/Resident.h"
#include "platform/core/StartOptions.h"
#include "tray/CollectorRole.h"
#include "tray/CollectorStarter.h"
#include "watcher/AgentSetup.h"
#include "watcher/Commands.h"
#include "watcher/Watcher.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonObject>
#include <QThread>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// A start reads the whole log of events.
constexpr auto kStartTime = 60s;
constexpr auto kAnswerTime = 3s;
// As the app gives its collector at the end.
constexpr auto kStopTime = 30s;

int storeOnly(const QString &program, const AppPaths &paths)
{
    Collector collector(paths, Collector::Options());
    const InstanceLock::Result started = collector.start();
    if (started == InstanceLock::Result::Taken)
        printLine(u"%1: listening at %2"_s.arg(program, collector.place()));
    return runResident(program, paths, started, collector.errorString());
}

// Watches in this process, and stores in one of its own: a hook has to be answered at once,
// whatever the database does.
int watch(const QString &program, const AppPaths &paths, bool storesToo)
{
    Watcher watcher(paths, Watcher::systemOptions(paths, false));
    const InstanceLock::Result started = watcher.start();
    std::unique_ptr<CollectorStarter> storing;
    if (storesToo && started == InstanceLock::Result::Taken) {
        storing = std::make_unique<CollectorStarter>(paths, CollectorStarter::Options());
        QObject::connect(storing.get(), &CollectorStarter::changed, storing.get(),
                         [&program, starter = storing.get()] {
                             if (starter->state() == CollectorStarter::State::Waiting)
                                 printErrorLine(program + u": "_s + starter->reason());
                         });
        storing->start();
    }
    const int code = runResident(program, paths, started, watcher.errorString());
    if (storing)
        storing->stopNow(kStopTime);
    watcher.stop();
    return code;
}

int run(const QString &program, const AppPaths &paths, const CollectorParts &parts)
{
    return parts.watching ? watch(program, paths, parts.storing) : storeOnly(program, paths);
}

int failed(const QString &program, const QString &error)
{
    printErrorLine(program + u": "_s + error);
    return 1;
}

int startStoring(const QString &program, const AppPaths &paths)
{
    if (isProgramRunning(paths, App::Collector)) {
        printLine(u"already running"_s);
        return 0;
    }
    QString error;
    if (!ensurePrivateFolder(paths.root(), &error) ||
        !startDetached(QCoreApplication::applicationFilePath(),
                       paths.arguments() << u"run"_s << u"storing"_s, paths.root(), &error))
        return failed(program, error);
    const QDeadlineTimer deadline(kStartTime);
    while (!deadline.hasExpired()) {
        if (const auto status =
                askProgram(paths, App::Collector, {{"do"_L1, "status"_L1}}, kAnswerTime)) {
            printLine(u"started, version %1"_s.arg(status->value("version"_L1).toString()));
            return 0;
        }
        QThread::msleep(100);
    }
    return failed(program, u"it did not start; `%1 run` says why"_s.arg(program));
}

int start(const QString &program, const AppPaths &paths, const CollectorParts &parts, bool isNamed)
{
    if (!parts.watching)
        return startStoring(program, paths);
    // The program that it starts, this one or the app, stores the board too where that is wanted.
    QStringList arguments{u"start"_s};
    if (isNamed)
        arguments.append(u"--only"_s);
    return runWatcherCommand(program, paths, arguments);
}

int stopStoring(const QString &program, const AppPaths &paths)
{
    const bool runs = isProgramRunning(paths, App::Collector);
    if (QString error; !stopProgram(paths, App::Collector, &error))
        return failed(program, error);
    printLine(runs ? u"stopped"_s : u"not running"_s);
    return 0;
}

int stop(const QString &program, const AppPaths &paths, const std::optional<CollectorParts> &named)
{
    if (named && named->storing)
        return stopStoring(program, paths);
    if (named)
        return runWatcherCommand(program, paths, {u"stop"_s});
    int code = 0;
    // First, as it stops the other part that it started, and would start it again. On a computer
    // without agents nothing is written for them.
    const bool watches = isProgramRunning(paths, App::Watcher) || hasAgentsToWatch(paths);
    if (watches)
        code = runWatcherCommand(program, paths, {u"stop"_s});
    if (!watches || isProgramRunning(paths, App::Collector))
        code = std::max(code, stopStoring(program, paths));
    return code;
}

// The service has files of its own, so the commands without "service" do not reach it.
int withHint(int code, const AppPaths &paths)
{
    if (code != 0 && isServiceRunning(paths))
        printErrorLine(u"The collector of this computer runs as a Windows service: say \"service\" "
                       "before the command, such as \"service status\""_s);
    return code;
}

int status(const QString &program, const AppPaths &paths, QStringList arguments)
{
    const auto named = partNamed(arguments.value(1));
    if (named)
        arguments.removeAt(1);
    if (named && named->storing) {
        if (arguments.size() > 1)
            return wrongUsage(program, u"\"status storing\" takes nothing more"_s, u"status"_s);
        return withHint(printCollectorStatus(paths), paths);
    }
    // With options it is about the hooks.
    if (named || arguments.size() > 1)
        return runWatcherCommand(program, paths, arguments);
    const CollectorParts parts = partsToRun(paths);
    const bool watches = parts.watching || isProgramRunning(paths, App::Watcher);
    const bool stores = parts.storing || isProgramRunning(paths, App::Collector);
    int code = 0;
    if (watches && stores)
        printLine(u"Watching this computer's agents:"_s);
    if (watches)
        code = runWatcherCommand(program, paths, arguments);
    if (watches && stores)
        printLine(u"Storing the board:"_s);
    if (stores)
        code = std::max(code, withHint(printCollectorStatus(paths), paths));
    return code;
}

// For the installers, after an upgrade: what names our programs by their path is put right, also
// when none of them is started. The caller has moved the folders already.
int renew(const QString &program, const AppPaths &paths)
{
    QStringList errors = renewAgentFolders(paths);
    const auto old = oldSignIn(paths);
    const auto now = systemAutostart(paths, App::Watcher);
    if (QString error;
        old && now && QFileInfo(trayProgram()).isFile() && !moveSignIn(*old, *now, &error))
        errors.append(error);
    for (const QString &error : std::as_const(errors))
        printErrorLine(program + u": "_s + error);
    if (!errors.isEmpty())
        return 1;
    renewed(paths);
    return 0;
}

// Whether this computer stores the board. `run` and the app read it as they start.
int role(const QString &program, const AppPaths &paths, const QString &wanted)
{
    const CollectorRoleFile file = readCollectorRole(paths);
    if (!file.error.isEmpty())
        return failed(program, file.error);
    if (wanted.isEmpty()) {
        const CollectorParts parts = partsToRun(paths);
        printLine(file.role == CollectorRole::Secondary
                      ? u"secondary: it keeps a copy of the board of \"%1\""_s.arg(file.primary)
                  : parts.storing ? u"primary: it stores the board"_s
                                  : u"off: it only sends to another collector"_s);
        printLine(parts.watching ? u"It watches this computer's agents."_s
                                 : u"It does not watch this computer's agents."_s);
        return 0;
    }
    if (isServiceRunning(paths))
        return failed(program, u"the board of this computer is stored by a Windows service"_s);
    if (file.role == CollectorRole::Secondary && wanted == "primary"_L1)
        return failed(program, u"a secondary becomes the primary in the collector's settings: "
                               "Make This the Primary"_s);
    QString error;
    if (!writeCollectorRole(paths,
                            wanted == "primary"_L1 ? CollectorRole::Primary : CollectorRole::Off,
                            &error, RoleWrite::Always))
        return failed(program, error);
    const bool runs = isProgramRunning(paths, App::Collector) ||
                      (hasAgentsToWatch(paths) && isProgramRunning(paths, App::Watcher));
    printLine(runs ? u"done; stop the collector and start it again for this to count"_s
                   : u"done"_s);
    return 0;
}

} // namespace

QString collectorProgramUsage()
{
    return u"run|start|stop [watching|storing]|status [watching|storing]|"
           "role [primary|off]|connect [<address>]|move "
           "[<address>]|collectors|pause|resume|autostart on|off|status|"
           "install|uninstall|renew|skill|summary|link|open|summarize|terminal [options]|"
           "pair|machines [remove|allow-secondary|deny-secondary <number or name>]|"
           "step-down <number or name> [secondary|off|refuse]|"_s +
           QLatin1StringView(kCategoryUsage) + u"|service <command>"_s;
}

int runCollectorProgram(const QString &program, const AppPaths &paths, const QStringList &arguments)
{
    const QString command = arguments.value(0);
    const qsizetype count = arguments.size();
    const auto wrong = [&](const QString &error) {
        return wrongUsage(program, error, collectorProgramUsage());
    };
    if (command.isEmpty())
        return wrong(u"expected a command"_s);
    if (command == "run"_L1 || command == "start"_L1 || command == "stop"_L1) {
        const auto named = partNamed(arguments.value(1));
        if (count > 2 || (count == 2 && !named))
            return wrong(u"\"%1\" takes watching, storing, or nothing"_s.arg(command));
        if (command == "stop"_L1)
            return withHint(stop(program, paths, named), paths);
        const CollectorParts parts = named.value_or(partsToRun(paths));
        return command == "run"_L1 ? withHint(run(program, paths, parts), paths)
                                   : start(program, paths, parts, named.has_value());
    }
    if (command == "status"_L1)
        return status(program, paths, arguments);
    if (command == "autostart"_L1)
        return runWatcherCommand(program, paths, arguments);
    if (command == "renew"_L1)
        return count == 1 ? renew(program, paths) : wrong(u"\"renew\" takes nothing more"_s);
    if (command == "role"_L1) {
        if (count > 2 ||
            (count == 2 && arguments.at(1) != "primary"_L1 && arguments.at(1) != "off"_L1))
            return wrong(u"\"role\" takes primary, off, or nothing"_s);
        return role(program, paths, arguments.value(1));
    }
    if (command == "service"_L1)
        return runServiceCommand(program, paths, arguments);
    if (command == "pair"_L1) {
        if (count > 1)
            return wrong(u"\"pair\" lets another computer in. For the other direction, say: "
                         "connect %1"_s.arg(arguments.at(1)));
        return withHint(pairAMachine(paths), paths);
    }
    if (command == "machines"_L1) {
        if (count == 1)
            return withHint(printMachines(paths), paths);
        const auto change = machineChangeOf(arguments.at(1));
        if (count != 3 || !change)
            return wrong(u"that is not how \"machines\" is used"_s);
        return withHint(changeMachine(paths, *change, arguments.at(2)), paths);
    }
    if (command == "step-down"_L1) {
        if (count != 2 && (count != 3 || !isStepDownAnswer(arguments.at(2))))
            return wrong(u"that is not how \"step-down\" is used"_s);
        return withHint(stepDown(paths, arguments.at(1), arguments.value(2)), paths);
    }
    if (command == "categories"_L1) {
        if (!isCategoryCommand(arguments))
            return wrong(u"that is not how \"categories\" is used"_s);
        return withHint(runCategoryCommand(paths, arguments), paths);
    }
    if (!isWatcherCommand(command))
        return wrong(u"unknown command \"%1\""_s.arg(command));
    return runWatcherCommand(program, paths, arguments);
}

} // namespace highraven
