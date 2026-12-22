#include "collector/ServiceCommand.h"

#include "collector/CategoryCommands.h"
#include "collector/Collector.h"
#include "collector/CollectorMove.h"
#include "collector/MachineCommands.h"
#include "collector/ServiceInstall.h"
#include "collector/StatusCommand.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/Administrator.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/Console.h"
#include "platform/core/LogFile.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/ServiceRun.h"
#include "platform/core/StartOptions.h"
#include "platform/core/SystemChanges.h"

#include <highraven/Version.h>

#include <QCoreApplication>
#include <QDir>

#include <windows.h>

#include <optional>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// What the service ends with when it cannot serve. Windows then starts it again after a while, as
// the reason can pass, such as a port in use.
constexpr quint32 kCannotStart = 1;
constexpr quint32 kRunsAlready = 2;

constexpr auto kAnswerTime = 2s;

const QString kUsage = u"install [--move-data [<folder>]]|uninstall|start|stop|status|pair|"
                       "machines [remove|allow-secondary|deny-secondary <number or name>]|"
                       "step-down <number or name> [secondary|off|refuse]|"_s +
                       QLatin1StringView(kCategoryUsage) + u"|run"_s;

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

ServicePlaces placesOf(const AppPaths &paths)
{
    const AppPaths data =
        paths.isTest() ? paths : AppPaths::installedIn(programDataFolder() + u"/High Raven"_s);
    ServicePlaces places{QCoreApplication::applicationDirPath(), QString(), data};
    places.programs = programFilesFolder() + u"/High Raven Collector"_s;
    if (paths.isTest()) // beside the installed one
        places.programs += u" ("_s + places.name() + u')';
    return places;
}

QString logFile(const AppPaths &data)
{
    return data.dataFolder(App::Collector) + u"/collector.log"_s;
}

// "highraven-collector 0.2.0" of a program, or nothing when it does not start.
std::optional<QString> versionOf(const QString &program)
{
    ChildCommand command;
    command.program = program;
    command.arguments = {u"--version"_s};
    const ChildResult result = runChild(command);
    if (!result.succeeded())
        return std::nullopt;
    return QString::fromUtf8(result.output).trimmed();
}

// One command, from a terminal.
class ServiceCommand
{
public:
    ServiceCommand(const QString &program, const AppPaths &paths)
        : m_program(program), m_places(placesOf(paths)), m_services(systemServices())
    {
    }

    int install(const std::optional<AppPaths> &from)
    {
        if (!mayChange())
            return failed();
        // While the files of this process are still the user's.
        std::unique_ptr<CollectorMove> move;
        if (from) {
            move = CollectorMove::prepare(*from, &m_error);
            if (!move)
                return failed();
        } else if (!m_places.data.isTest() &&
                   askProgram(AppPaths(), App::Collector, {{"do"_L1, "status"_L1}}, kAnswerTime)) {
            m_error = u"your own collector runs, and has the port. Stop it first, and to keep what "
                      "it knows, add --move-data"_s;
            return failed();
        }
        if (!work() || !makeDataFolder())
            return failed();
        // A program with a missing library then says so to us, and not in a window.
        SetErrorMode(SEM_FAILCRITICALERRORS);
        ServiceInstall steps(m_places, *m_services, [](const QString &file, QString *error) {
            if (versionOf(file))
                return true;
            *error = u"the copy of the program does not start: %1"_s.arg(native(file));
            return false;
        });
        printLine(u"Setting up the service. A start with many events takes some seconds."_s);
        if (!steps.install(move.get(), &m_error)) {
            QString ignored;
            if (m_services->find(m_places.name(), &ignored))
                printErrorLine(u"its log: "_s + native(logFile(m_places.data)));
            return failed();
        }
        printLine(u"The service %1 runs, and starts with the computer. Its data is in %2"_s.arg(
            m_places.name(), native(m_places.data.root())));
        if (move)
            finishMove(*move, *from);
        if (!m_places.data.isTest())
            tellWhatIsNext(move != nullptr);
        return 0;
    }

    int uninstall()
    {
        if (!mayChange() || !work())
            return failed();
        ServiceInstall steps(m_places, *m_services, {});
        QString left;
        if (!steps.uninstall(&left, &m_error))
            return failed();
        printLine(u"The service %1 is removed. Its data stays in %2"_s.arg(
            m_places.name(), native(m_places.data.root())));
        if (!left.isEmpty())
            printLine(u"This program runs from %1, or a file in it is in use. Delete it when it is "
                      "not"_s.arg(native(left)));
        if (!m_places.data.isTest())
            printLine(u"If you made a firewall rule for it, remove that as well: "
                      "Remove-NetFirewallRule -DisplayName \"High Raven Collector\""_s);
        return 0;
    }

    int start()
    {
        if (!mayChange() || !m_services->start(m_places.name(), &m_error))
            return failed();
        printLine(u"started"_s);
        return 0;
    }

    int stop()
    {
        if (!mayChange() || !m_services->stop(m_places.name(), &m_error))
            return failed();
        printLine(u"stopped"_s);
        return 0;
    }

    int status()
    {
        const auto info = m_services->find(m_places.name(), &m_error);
        if (!info) {
            if (!m_error.isEmpty())
                return failed();
            printLine(u"there is no service %1"_s.arg(m_places.name()));
            return 1;
        }
        printLine(u"the service %1 %2"_s.arg(m_places.name(), sentence(*info)));
        printLine(u"its program: "_s + info->command);
        const QString mine = m_program + u' ' + QLatin1StringView(kVersion);
        if (const auto its = versionOf(m_places.program()); its && *its != mine)
            printLine(u"it is %1, and this is %2: \"service install\" brings it to this one"_s.arg(
                *its, mine));
        printLine(u"its log: "_s + native(logFile(m_places.data)));
        if (info->state != ServiceInfo::State::Running)
            return 1;
        if (!isAdministrator()) {
            printLine(u"in an administrator's terminal this also says what it holds"_s);
            return 0;
        }
        return work() ? printCollectorStatus(m_places.data) : failed();
    }

    int pair() { return mayAsk() ? pairAMachine(m_places.data) : failed(); }
    int machines() { return mayAsk() ? printMachines(m_places.data) : failed(); }
    int change(MachineChange change, const QString &which)
    {
        return mayAsk() ? changeMachine(m_places.data, change, which) : failed();
    }
    int categories(const QStringList &arguments)
    {
        return mayAsk() ? runCategoryCommand(m_places.data, arguments) : failed();
    }
    int stepDown(const QString &which, const QString &then)
    {
        return mayAsk() ? highraven::stepDown(m_places.data, which, then) : failed();
    }

    // From Windows, with no terminal: what there is to say goes to the log.
    int run()
    {
        const bool isService =
            runAsService(m_places.name(), [this](ServiceStates &states) { return serve(states); });
        if (isService)
            return 0;
        m_error = u"only Windows starts this. Use \"service start\", or \"run\" for a collector "
                  "without a service"_s;
        return failed();
    }

private:
    int failed() const
    {
        if (!m_error.isEmpty())
            printErrorLine(m_program + u": "_s + m_error);
        return 1;
    }

    bool needAdministrator()
    {
        if (isAdministrator())
            return true;
        m_error = u"this needs an administrator's terminal. In the Start menu, right-click "
                  "Terminal, choose \"Run as administrator\", and give the command again there"_s;
        return false;
    }

    bool mayChange()
    {
        if (maySetUpSystem())
            return needAdministrator();
        m_error = u"HIGHRAVEN_NO_SYSTEM is set, so nothing is changed"_s;
        return false;
    }

    bool work() { return workForService(serviceAccountSid(m_places.name()), &m_error); }
    // The file that opens the collector is for the service and administrators.
    bool mayAsk() { return needAdministrator() && work(); }

    // Made here and not by the service, which may not write beside it.
    bool makeDataFolder()
    {
        const QString root = m_places.data.root();
        const QString sid = serviceAccountSid(m_places.name());
        // Again afterwards: another program can have made it in between.
        return isSafeForService(root, sid, &m_error) && ensurePrivateFolder(root, &m_error) &&
               isSafeForService(root, sid, &m_error);
    }

    void finishMove(CollectorMove &move, const AppPaths &from)
    {
        const QString aside = move.setAside(&m_error);
        if (aside.isEmpty()) {
            printErrorLine(u"The old collector's files could not be put aside, so do not start it "
                           "again: "_s +
                           m_error);
        } else {
            printLine(u"It has taken over the collector that was there, and the paired computers "
                      "stay paired. The old files are in "_s +
                      native(aside));
        }
        const auto autostart = systemAutostart(from, App::Collector);
        if (autostart && autostart->state() != Autostart::State::Off) {
            QString error;
            if (autostart->setOn(false, &error))
                printLine(u"The old one no longer starts when you sign in."_s);
            else
                printErrorLine(u"The old one still starts when you sign in: "_s + error);
        }
    }

    void tellWhatIsNext(bool hasMoved) const
    {
        if (!hasMoved)
            printLine(u"Pair each computer with it, this one as well: \"%1 service pair\" here, "
                      "and \"Connect to a Collector…\" in Reporter's menu there."_s.arg(m_program));
        printLine(u"Windows does not ask about the network for a service. To let other computers "
                  "reach it, give this command in PowerShell:"_s);
        printLine(
            u"New-NetFirewallRule -DisplayName \"High Raven Collector\" -Direction Inbound "
            "-Action Allow -Profile Private -Program \"%1\""_s.arg(native(m_places.program())));
    }

    static QString sentence(const ServiceInfo &info)
    {
        switch (info.state) {
        case ServiceInfo::State::Running:
            return u"runs (process %1)"_s.arg(info.processId);
        case ServiceInfo::State::Starting:
            return u"is starting"_s;
        case ServiceInfo::State::Stopping:
            return u"is stopping"_s;
        case ServiceInfo::State::Stopped:
            break;
        }
        return info.failure.isEmpty() ? u"is stopped"_s : u"is stopped: "_s + info.failure;
    }

    quint32 serve(ServiceStates &states) const
    {
        const AppPaths &paths = m_places.data;
        if (QString error; !ensurePrivateFolder(paths.dataFolder(App::Collector), &error)) {
            qCritical("%s", qPrintable(error)); // nowhere, unless a debugger looks
            return kCannotStart;
        }
        logToFile(logFile(paths));
        qInfo("version %s starts", kVersion);
        // The logon entries are the user's, and not the service's.
        auto collector = std::make_unique<Collector>(paths, Collector::Options());
        switch (collector->start()) {
        case InstanceLock::Result::AlreadyRunning:
            qCritical("another collector runs with the same data");
            return kRunsAlready;
        case InstanceLock::Result::Failed:
            qCritical("cannot start: %s", qPrintable(collector->errorString()));
            return kCannotStart;
        case InstanceLock::Result::Taken:
            break;
        }
        qInfo("listening at %s", qPrintable(collector->place()));
        states.running();
        QCoreApplication::exec();
        states.stopping(); // when it ended by itself
        collector.reset();
        qInfo("stopped");
        return 0;
    }

    const QString m_program;
    const ServicePlaces m_places;
    const std::unique_ptr<ServiceControl> m_services;
    QString m_error;
};

} // namespace

int runServiceCommand(const QString &program, const AppPaths &paths, const QStringList &arguments)
{
    const QString what = arguments.value(1);
    const qsizetype count = arguments.size();
    ServiceCommand command(program, paths);
    if (what == "install"_L1 && count == 2)
        return command.install(std::nullopt);
    if (what == "install"_L1 && count <= 4 && arguments.at(2) == "--move-data"_L1)
        return command.install(count == 4 ? AppPaths(arguments.at(3)) : AppPaths());
    if (const auto change = machineChangeOf(arguments.value(2));
        what == "machines"_L1 && count == 4 && change)
        return command.change(*change, arguments.at(3));
    if (what == "step-down"_L1 && (count == 3 || (count == 4 && isStepDownAnswer(arguments.at(3)))))
        return command.stepDown(arguments.at(2), arguments.value(3));
    if (isCategoryCommand(arguments.sliced(1)))
        return command.categories(arguments.sliced(1));
    if (count == 2) {
        if (what == "uninstall"_L1)
            return command.uninstall();
        if (what == "start"_L1)
            return command.start();
        if (what == "stop"_L1)
            return command.stop();
        if (what == "status"_L1)
            return command.status();
        if (what == "pair"_L1)
            return command.pair();
        if (what == "machines"_L1)
            return command.machines();
        if (what == "run"_L1)
            return command.run();
    }
    return wrongUsage(program, u"what about the service?"_s, u"service "_s + kUsage);
}

bool isServiceRunning(const AppPaths &paths)
{
    if (paths.isTest())
        return false;
    QString error;
    const auto info = systemServices()->find(placesOf(paths).name(), &error);
    return info && info->state != ServiceInfo::State::Stopped;
}

} // namespace highraven
