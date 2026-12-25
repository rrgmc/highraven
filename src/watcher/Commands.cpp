#include "watcher/Commands.h"

#include "platform/channel/AutostartCommand.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/StopProgram.h"
#include "platform/channel/UiOpener.h"
#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/Console.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/OldNames.h"
#include "platform/core/Programs.h"
#include "platform/core/StartOptions.h"
#include "platform/terminal/Terminal.h"
#include "watcher/Agent.h"
#include "watcher/AgentFolders.h"
#include "watcher/AgentSetup.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/CollectorCommands.h"
#include "watcher/Endpoint.h"
#include "watcher/PullRequests.h"
#include "watcher/SessionCommand.h"
#include "watcher/Skill.h"
#include "watcher/Spool.h"
#include "watcher/Text.h"
#include "watcher/TrackingPause.h"
#include "watcher/WatcherConfig.h"
#include "watcher/WatcherStart.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QThread>

#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr int kDone = 0;
constexpr int kFailed = 1;

constexpr auto kStartTime = 15s;
constexpr auto kAnswerTime = 3s;
// Longer than the summary itself may take.
constexpr auto kSummaryTime = 70s;
constexpr auto kTerminalTime = 8s;

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

std::optional<QJsonObject> askWatcher(const AppPaths &paths, const QJsonObject &request,
                                      std::chrono::milliseconds limit)
{
    return askProgram(paths, App::Watcher, request, limit);
}

// One command with its options.
class Command
{
public:
    Command(const QString &program, const AppPaths &paths, const QStringList &arguments)
        : m_program(program), m_paths(paths), m_arguments(arguments)
    {
    }

    const AppPaths &paths() const { return m_paths; }

    void option(const QString &name, const QString &value = {})
    {
        m_parser.addOption(QCommandLineOption(name, QString(), value));
        m_usage += value.isEmpty() ? u" [--%1]"_s.arg(name) : u" [--%1 <%2>]"_s.arg(name, value);
    }
    // False when the arguments are something else; say so with wrong().
    bool parse()
    {
        m_parser.setOptionsAfterPositionalArgumentsMode(QCommandLineParser::ParseAsOptions);
        if (!m_parser.parse(m_arguments))
            m_error = m_parser.errorText();
        else if (const QStringList rest = m_parser.positionalArguments(); !rest.isEmpty())
            m_error = u"unexpected argument \"%1\""_s.arg(rest.first());
        return m_error.isEmpty();
    }
    QString value(const QString &name) const { return m_parser.value(name); }
    QStringList values(const QString &name) const { return m_parser.values(name); }
    bool isSet(const QString &name) const { return m_parser.isSet(name); }

    int wrong(const QString &error = {}) const
    {
        return wrongUsage(m_program, error.isEmpty() ? m_error : error,
                          m_arguments.first() + m_usage);
    }
    int failed(const QString &error) const
    {
        printErrorLine(m_program + u": "_s + error);
        return kFailed;
    }
    static int done(const QString &line)
    {
        printLine(line);
        return kDone;
    }

private:
    QString m_program;
    const AppPaths &m_paths;
    QStringList m_arguments; // the command's name first, where the parser expects the program's
    QCommandLineParser m_parser;
    QString m_usage;
    QString m_error;
};

bool isRunning(const AppPaths &paths)
{
    return isProgramRunning(paths, App::Watcher);
}

QJsonObject readEndpoint(const AppPaths &paths)
{
    QFile file(paths.watcherEndpointFile());
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

int start(Command &command)
{
    command.option(u"only"_s);
    if (!command.parse())
        return command.wrong();
    if (isRunning(command.paths()))
        return Command::done(u"already running"_s);
    QString error;
    // It would say so where nobody looks.
    if (!WatcherConfig::load(command.paths(), error) ||
        !startWatcher(command.paths(), &error, command.isSet(u"only"_s)))
        return command.failed(error);
    const QDeadlineTimer deadline(kStartTime);
    while (!deadline.hasExpired()) {
        if (const auto status = askWatcher(command.paths(), {{"do"_L1, "status"_L1}}, kAnswerTime))
            return Command::done(
                u"started, version %1"_s.arg(status->value("version"_L1).toString()));
        QThread::msleep(50);
    }
    return command.failed(u"it did not start; its log may say why: %1"_s.arg(
        native(command.paths().dataFolder(App::Watcher) + u"/watcher.log"_s)));
}

int stop(Command &command)
{
    if (!command.parse())
        return command.wrong();
    const AppPaths &paths = command.paths();
    {
        InstanceLock lock(paths, App::Watcher);
        const InstanceLock::Result taken = lock.take();
        if (taken == InstanceLock::Result::Failed)
            return command.failed(lock.errorString());
        if (taken == InstanceLock::Result::Taken) {
            // It is meant to stay stopped, so hooks are kept from starting it.
            QString error;
            if (!Endpoint(paths).withdraw(true, &error))
                return command.failed(error);
            return Command::done(u"not running; hooks will not start it"_s);
        }
    }
    if (QString error; !stopProgram(paths, App::Watcher, &error))
        return command.failed(error);
    return Command::done(u"stopped; hooks will not start it"_s);
}

int pause(Command &command, bool paused)
{
    if (!command.parse())
        return command.wrong();
    if (QString error; !setTrackingPaused(command.paths(), paused, &error))
        return command.failed(error);
    return Command::done(paused ? u"tracking is paused: what sessions do from now on is neither "
                                  "sent nor kept, until `resume`"_s
                                : u"tracking is on"_s);
}

QString ago(const QString &time)
{
    const QDateTime at = QDateTime::fromString(time, Qt::ISODate);
    return at.isValid() ? at.toLocalTime().toString(u"yyyy-MM-dd HH:mm:ss"_s) : u"never"_s;
}

void printStatus(const QJsonObject &status, const AppPaths &paths)
{
    printLine(u"running: version %1, process %2, since %3 (data in %4)"_s.arg(
        status.value("version"_L1).toString(), QString::number(status.value("pid"_L1).toInteger()),
        ago(status.value("since"_L1).toString()), native(paths.dataFolder(App::Watcher))));
    printLine(u"machine \"%1\", %2 sessions known, %3 events in hand"_s.arg(
        status.value("machine"_L1).toString(),
        QString::number(status.value("sessions"_L1).toInteger()),
        QString::number(status.value("in_hand"_L1).toInteger())));
    const QJsonArray collectors = status.value("collectors"_L1).toArray();
    if (collectors.isEmpty())
        printLine(u"no collector is paired, so nothing is sent anywhere: run `connect`"_s);
    for (const QJsonValue &collector : collectors) {
        printLine(u"collector \"%1\" at %2: %3%4, %5 events waiting (%6), last sent %7"_s.arg(
            collector["name"_L1].toString(), collector["address"_L1].toString(),
            collector["reached"_L1].toBool() ? u"reached"_s : u"not reached"_s,
            collector["followed"_L1].toBool() ? u", followed"_s : QString(),
            QString::number(collector["queued"_L1].toInteger()),
            QLocale::c().formattedDataSize(collector["queued_bytes"_L1].toInteger()),
            ago(collector["last_sent"_L1].toString())));
        if (const qint64 lost =
                collector["refused"_L1].toInteger() + collector["dropped"_L1].toInteger();
            lost > 0)
            printLine(u"  %1 events were refused or dropped; the log says which"_s.arg(lost));
        if (const QString error = collector["last_error"_L1].toString(); !error.isEmpty())
            printLine(u"  last error: "_s + error);
    }
    const QJsonObject moves = status.value("moves"_L1).toObject();
    const QJsonArray offers = moves.value("offers"_L1).toArray();
    for (const QJsonValue &offer : offers) {
        printLine(u"%1 is the new primary, in place of %2: answer with `move`"_s.arg(
            offer["to"_L1].toString(), offer["from"_L1].toString()));
    }
    const QJsonArray moving = moves.value("moving"_L1).toArray();
    for (const QJsonValue &one : moving)
        printLine(u"moves from %1 once the new primary answers"_s.arg(one["from"_L1].toString()));
    if (const QString error = moves.value("error"_L1).toString(); !error.isEmpty())
        printLine(u"  last move: "_s + error);
    const QJsonArray unreadable = status.value("unreadable"_L1).toArray();
    for (const QJsonValue &problem : unreadable) {
        printLine(u"cannot read %1 of %2 since %3: %4"_s.arg(
            problem["what"_L1].toString(), problem["agent"_L1].toString(),
            ago(problem["since"_L1].toString()), problem["why"_L1].toString()));
    }
    if (!unreadable.isEmpty())
        printLine(u"  an update may have changed how it writes that; the rest goes on"_s);
    const QJsonObject summaries = status.value("summaries"_L1).toObject();
    printLine(u"automatic summaries: %1, last sent %2"_s.arg(
        summaries.value("automatic"_L1).toBool() ? u"on"_s : u"off"_s,
        ago(summaries.value("last_sent"_L1).toString())));
    if (const QString error = summaries.value("last_error"_L1).toString(); !error.isEmpty())
        printLine(u"  last error: "_s + error);
    const QJsonObject progress = status.value("progress"_L1).toObject();
    printLine(u"automatic progress reports: %1, last sent %2"_s.arg(
        progress.value("automatic"_L1).toBool() ? u"on"_s : u"off"_s,
        ago(progress.value("last_sent"_L1).toString())));
    if (const QString error = progress.value("last_error"_L1).toString(); !error.isEmpty())
        printLine(u"  last error: "_s + error);
    const QJsonObject usage = status.value("usage"_L1).toObject();
    printLine(u"reading how much of the accounts' plans is used: %1"_s.arg(
        usage.value("on"_L1).toBool() ? u"on"_s : u"off"_s));
    const QJsonArray accounts = usage.value("accounts"_L1).toArray();
    for (const QJsonValue &account : accounts) {
        const QString error = account["error"_L1].toString();
        printLine(u"  %1 in %2: last read %3%4"_s.arg(
            account["agent"_L1].toString(), account["place"_L1].toString(),
            ago(account["read"_L1].toString()), error.isEmpty() ? QString() : u"; "_s + error));
    }
}

// Such as "claude|codex".
QString agentNames(const QString &between)
{
    QStringList names;
    const QList<const Agent *> agents = allAgents();
    for (const Agent *agent : agents)
        names.append(agent->name());
    return names.join(between);
}

// Whether --agent is one of them, or not given.
bool isAgentKnown(const Command &command)
{
    const QString name = command.value(u"agent"_s);
    return name.isEmpty() || agentNamed(name);
}

int wrongAgent(const Command &command)
{
    return command.wrong(u"--agent is one of: %1"_s.arg(agentNames(u", "_s)));
}

// A --dir, with the agent of --agent, or the one whose hooks it has had.
AgentFolder folderOf(const Command &command, const QString &path)
{
    AgentFolder folder{command.value(u"agent"_s), QFileInfo(path).absoluteFilePath()};
    if (!folder.agent.isEmpty())
        return folder;
    const QList<AgentFolder> known = agentFolders(command.paths());
    for (const AgentFolder &one : known) {
        if (agentNamed(one.agent) && QFileInfo(one.path) == QFileInfo(path))
            folder.agent = one.agent;
    }
    if (folder.agent.isEmpty())
        folder.agent = claudeAgent().name();
    return folder;
}

// What there is to say of the list of tasks that the agent keeps, or not, or empty.
QString aboutTasks(const Agent &agent, const QString &folder)
{
    if (!agent.hasTaskSetting() || !agent.hasUsed(folder))
        return {};
    QString error;
    const auto keeps = agent.keepsTasks(folder, &error);
    if (!keeps)
        return u"whether %1 keeps a list of its tasks is not known: %2"_s.arg(agent.title(), error);
    if (*keeps)
        return {};
    const bool isUsual = QFileInfo(folder) == QFileInfo(agent.usualFolder());
    const QString place = isUsual ? QString() : u" --dir \"%1\""_s.arg(native(folder));
    return u"%1 keeps no list of its tasks, so the dashboards have none to show. This turns it on: "
           "install --agent %2%3 --task-list"_s.arg(agent.title(), agent.name(), place);
}

int status(Command &command)
{
    command.option(u"dir"_s, u"config folder"_s);
    command.option(u"agent"_s, agentNames(u"|"_s));
    if (!command.parse())
        return command.wrong();
    if (!isAgentKnown(command))
        return wrongAgent(command);
    const auto answer = askWatcher(command.paths(), {{"do"_L1, "status"_L1}}, kAnswerTime);
    if (answer)
        printStatus(*answer, command.paths());
    else if (isRunning(command.paths()))
        printLine(u"running, but it does not answer"_s);
    else if (readEndpoint(command.paths()).value("stopped"_L1).toBool())
        printLine(u"stopped on purpose: hooks keep their events, and do not start it"_s);
    else
        printLine(u"not running: the next hook starts it"_s);
    if (isTrackingPaused(command.paths()))
        printLine(u"tracking is paused: hooks do nothing until `resume`"_s);
    QStringList folders = command.values(u"dir"_s);
    if (const Agent *agent = agentNamed(command.value(u"agent"_s)); agent && folders.isEmpty()) {
        if (const QString usual = agent->usualFolder(); !usual.isEmpty())
            folders.append(usual);
    }
    for (const QString &folder : std::as_const(folders)) {
        const AgentFolder place = folderOf(command, folder);
        const AgentHooks hooks = hooksIn(command.paths(), place);
        QString error;
        QString state;
        AgentHooks::State found = hooks.state(&error);
        if (found == AgentHooks::State::Installed && isBesideOutdated(command.paths(), place))
            found = AgentHooks::State::Outdated;
        switch (found) {
        case AgentHooks::State::Absent:
            state = u"not installed"_s;
            break;
        case AgentHooks::State::Outdated:
            state = u"not as `install` would write them now"_s;
            break;
        case AgentHooks::State::Installed:
            state = u"installed"_s;
            break;
        case AgentHooks::State::Unreadable:
            state = error;
            break;
        }
        printLine(u"hooks in %1: %2"_s.arg(native(folder), state));
        if (found != AgentHooks::State::Installed && found != AgentHooks::State::Outdated)
            continue;
        const Agent &agent = *agentNamed(place.agent);
        if (const QString trust = agent.trust(hooks); !trust.isEmpty())
            printLine(u"  "_s + trust);
        if (const QString tasks = aboutTasks(agent, place.path); !tasks.isEmpty())
            printLine(u"  "_s + tasks);
    }
    return answer ? kDone : kFailed;
}

// Out of every folder that has had them, or every one of the agent that is named: the program is
// about to go.
int uninstallEverywhere(const Command &command)
{
    bool isDone = true;
    QList<AgentFolder> folders = agentFolders(command.paths());
    if (const QString agent = command.value(u"agent"_s); !agent.isEmpty())
        folders.removeIf([&agent](const AgentFolder &folder) { return folder.agent != agent; });
    for (const AgentFolder &known : folders) {
        const QString &folder = known.path;
        if (!agentNamed(known.agent) || !QFileInfo(folder).isDir())
            continue;
        bool changed = false;
        QString error;
        if (clearAgentFolder(command.paths(), known, &error, &changed)) {
            printLine(changed ? u"hooks removed from %1"_s.arg(native(folder))
                              : u"%1 has none of our hooks"_s.arg(native(folder)));
            continue;
        }
        command.failed(u"%1: %2"_s.arg(native(folder), error));
        isDone = false;
    }
    if (folders.isEmpty())
        printLine(u"no folder has had our hooks"_s);
    return isDone ? kDone : kFailed;
}

int changeHooks(Command &command, bool install)
{
    command.option(u"dir"_s, u"config folder"_s);
    command.option(u"agent"_s, agentNames(u"|"_s));
    if (install)
        command.option(u"task-list"_s);
    if (!command.parse())
        return command.wrong();
    if (!isAgentKnown(command))
        return wrongAgent(command);
    QString folder = command.value(u"dir"_s);
    if (folder.isEmpty() && !install)
        return uninstallEverywhere(command);
    if (const Agent *agent = agentNamed(command.value(u"agent"_s)); agent && folder.isEmpty())
        folder = agent->usualFolder();
    if (folder.isEmpty())
        return command.wrong(u"--dir names the agent's config folder, such as ~/.claude"_s);
    if (!QFileInfo(folder).isDir()) // a typing error would make one that nothing reads
        return command.failed(u"%1 is no folder"_s.arg(native(folder)));
    const AgentFolder place = folderOf(command, folder);
    const Agent &agent = *agentNamed(place.agent);
    const bool keepTasks = install && command.isSet(u"task-list"_s);
    if (keepTasks && !agent.hasTaskSetting())
        return command.wrong(u"%1 has no setting for its list of tasks"_s.arg(agent.title()));
    const HooksChange result = install ? installAgentHooks(command.paths(), place)
                                       : uninstallAgentHooks(command.paths(), place);
    if (!result.error.isEmpty())
        return command.failed(result.error);
    const QString settings = native(place.path + u'/' + agent.hooks().file);
    for (const QString &backup : result.backups)
        printLine(u"the file as it was: %1"_s.arg(native(backup)));
    if (result.changed)
        printLine(install ? u"hooks installed in %1"_s.arg(settings)
                          : u"hooks removed from %1"_s.arg(settings));
    else
        printLine(install ? u"%1 has the hooks already"_s.arg(settings)
                          : u"%1 has none of our hooks"_s.arg(settings));
    if (!install)
        return kDone;
    if (const QString next = agent.afterInstall(); result.changed && !next.isEmpty())
        printLine(next);
    if (!keepTasks) {
        if (const QString tasks = aboutTasks(agent, place.path); !tasks.isEmpty())
            printLine(tasks);
        return kDone;
    }
    if (QString error; !agent.setKeepsTasks(place.path, true, &error))
        return command.failed(
            u"%1 did not take the setting for its list of tasks: %2"_s.arg(agent.title(), error));
    return Command::done(u"%1 keeps a list of its tasks now, in new sessions"_s.arg(agent.title()));
}

int skill(Command &command)
{
    command.option(u"dir"_s, u"config folder"_s);
    command.option(u"agent"_s, agentNames(u"|"_s));
    command.option(u"name"_s, u"skill"_s);
    command.option(u"force"_s);
    if (!command.parse())
        return command.wrong();
    if (!isAgentKnown(command))
        return wrongAgent(command);
    const QString folder = command.value(u"dir"_s);
    const AgentFolder place = folderOf(command, folder);
    const Agent &agent = *agentNamed(place.agent);
    if (!agent.takesSkill())
        return command.wrong(u"%1 has no use for our skills"_s.arg(agent.title()));
    const SkillSetup setup{.program = programFile(u"highraven-collector"_s),
                           .dataOption = command.paths().arguments(),
                           .atIntervals = agent.takesIntervals(),
                           .sign = agent.skillSign()};
    QString error;
    if (folder.isEmpty()) {
        const QString named = command.value(u"name"_s);
        const QString name = named.isEmpty() ? kSummarySkill : named;
        if (!ourSkills().contains(name))
            return command.failed(
                u"%1 is no skill of ours: %2"_s.arg(name, ourSkills().join(u", "_s)));
        const QString text = skillText(name, setup, &error);
        return text.isEmpty() ? command.failed(error) : Command::done(text.trimmed());
    }
    if (!QFileInfo(folder).isDir())
        return command.failed(u"%1 is no folder"_s.arg(native(folder)));
    if (!noteAgentFolder(command.paths(), place, &error) ||
        !writeSkills(folder, setup, command.isSet(u"force"_s), &error))
        return command.failed(error);
    QStringList files;
    for (const QString &name : ourSkills())
        files.append(native(skillFile(folder, name)));
    return Command::done(u"skills written to %1"_s.arg(files.join(u", "_s)));
}

// Hands an event over as the hook does, with more time: to the running Watcher, else by the spool.
// Says how in `how`.
bool handOver(const AppPaths &paths, const HandOver &event, QString *how, QString *error)
{
    // The lock before the file, as the hook does.
    const bool runs = isRunning(paths);
    const QJsonObject endpoint = readEndpoint(paths);
    if (const int port = endpoint.value("port"_L1).toInt(); port > 0 && runs) {
        QNetworkAccessManager network;
        network.setProxy(QNetworkProxy::NoProxy);
        QNetworkRequest request(QUrl(u"http://127.0.0.1:%1/hook"_s.arg(port)));
        request.setTransferTimeout(kAnswerTime);
        request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
        request.setRawHeader("Authorization",
                             "Bearer " + endpoint.value("token"_L1).toString().toUtf8());
        const std::unique_ptr<QNetworkReply> reply(network.post(request, event.toJson()));
        QEventLoop loop;
        QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
        if (!reply->isFinished())
            loop.exec();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 202) {
            *how = u"sent"_s;
            return true;
        }
    }
    if (!Spool(paths).write(event, error))
        return false;
    *how = u"kept until the collector runs"_s;
    // Whether it starts or not, the event is safe.
    if (!endpoint.value("stopped"_L1).toBool() && !isRunning(paths))
        startWatcher(paths, nullptr);
    return true;
}

void addSessionOptions(Command &command)
{
    command.option(u"session"_s, u"id"_s);
    command.option(u"agent"_s, agentNames(u"|"_s));
    // In the skills that an older version wrote. The collector names the accounts now.
    command.option(u"account"_s, u"unused"_s);
}

// The one whose shell this runs in, when nothing is given.
QString agentOf(const Command &command)
{
    if (const QString given = command.value(u"agent"_s); !given.isEmpty())
        return given;
    if (command.value(u"session"_s).trimmed().isEmpty()) {
        const QList<const Agent *> agents = allAgents();
        for (const Agent *agent : agents) {
            if (!agent->sessionOfShell().isEmpty())
                return agent->name();
        }
    }
    return claudeAgent().name();
}

QString sessionOf(const Command &command)
{
    const QString given = command.value(u"session"_s).trimmed();
    const Agent *agent = agentNamed(agentOf(command));
    return given.isEmpty() && agent ? agent->sessionOfShell() : given;
}

const QString kNoSession = QStringLiteral("no session: run it in one, or name one with --session");

int sendForSession(Command &command, SessionCommand event, const QString &what)
{
    if (isTrackingPaused(command.paths()))
        return command.failed(u"tracking is paused on this computer, so nothing is sent"_s);
    event.agent = agentOf(command);
    event.sessionId = sessionOf(command);
    event.folder = QDir::currentPath();
    if (event.sessionId.isEmpty())
        return command.failed(kNoSession);
    QString how;
    QString error;
    if (!handOver(command.paths(), event.handOver(), &how, &error))
        return command.failed(error);
    return Command::done(what + u' ' + how);
}

int summary(Command &command)
{
    command.option(u"text"_s, u"one line"_s);
    addSessionOptions(command);
    if (!command.parse())
        return command.wrong();
    SessionCommand event;
    event.summary = cleanLine(withoutSecrets(withoutLocalPaths(command.value(u"text"_s))));
    if (event.summary.isEmpty())
        return command.wrong(u"--text is missing"_s);
    return sendForSession(command, event, u"summary"_s);
}

int link(Command &command)
{
    command.option(u"pr"_s, u"address"_s);
    addSessionOptions(command);
    if (!command.parse())
        return command.wrong();
    SessionCommand event;
    const QStringList given = command.values(u"pr"_s);
    for (const QString &address : given) {
        const QString found = pullRequestFrom(address);
        if (found.isEmpty())
            return command.wrong(
                u"\"%1\" is not the address of a pull or merge request"_s.arg(cleanLine(address)));
        if (!event.pullRequests.contains(found))
            event.pullRequests.append(found);
    }
    if (event.pullRequests.isEmpty() || event.pullRequests.size() > kMaxPullRequests)
        return command.wrong(u"--pr is needed, %1 times at most"_s.arg(kMaxPullRequests));
    const qsizetype count = event.pullRequests.size();
    return sendForSession(command, event,
                          count == 1 ? u"link to the pull request"_s
                                     : u"links to %1 pull requests"_s.arg(count));
}

// Shows the session in the window on this computer. The collector need not run.
int open(Command &command)
{
    command.option(u"session"_s, u"id"_s);
    command.option(u"agent"_s, agentNames(u"|"_s));
    if (!command.parse())
        return command.wrong();
    if (!isAgentKnown(command))
        return wrongAgent(command);
    const QString session = sessionOf(command);
    if (session.isEmpty())
        return command.failed(kNoSession);
    QString error;
    if (openInUi(command.paths(), agentOf(command) + u':' + session, {}, &error))
        return Command::done(u"opened in High Raven"_s);
    // The headless package of Linux has none.
    if (!QFileInfo(programFile(u"highraven"_s)).isFile())
        error = u"the High Raven window is not installed on this computer"_s;
    return command.failed(error);
}

int summarize(Command &command)
{
    command.option(u"session"_s, u"id"_s);
    command.option(u"agent"_s, agentNames(u"|"_s));
    command.option(u"progress"_s);
    command.option(u"dry-run"_s);
    if (!command.parse())
        return command.wrong();
    const QString session = sessionOf(command);
    if (session.isEmpty())
        return command.failed(kNoSession);
    const auto answer =
        askWatcher(command.paths(),
                   {{"do"_L1, "summarize"_L1},
                    {"session"_L1, agentOf(command) + u':' + session},
                    {"what"_L1, command.isSet(u"progress"_s) ? "progress"_L1 : "summary"_L1},
                    {"dry_run"_L1, command.isSet(u"dry-run"_s)}},
                   kSummaryTime);
    if (!answer)
        return command.failed(u"the collector does not run, or did not answer"_s);
    if (!answer->value("ok"_L1).toBool())
        return command.failed(answer->value("error"_L1).toString());
    return Command::done(answer->value("summary"_L1).toString());
}

// Brings the terminal of a session to the front. The UI runs it, in a process of its own, as
// showTerminal() needs.
int terminal(Command &command)
{
    command.option(u"session"_s, u"id"_s);
    command.option(u"agent"_s, agentNames(u"|"_s));
    if (!command.parse())
        return command.wrong();
    const QString session = sessionOf(command);
    if (session.isEmpty())
        return command.failed(kNoSession);
    const auto answer = askWatcher(
        command.paths(),
        {{"do"_L1, "process"_L1}, {"session"_L1, agentOf(command) + u':' + session}}, kAnswerTime);
    if (!answer)
        return command.failed(u"the collector does not run, or did not answer"_s);
    if (!answer->value("ok"_L1).toBool())
        return command.failed(answer->value("error"_L1).toString());

    // It asks other programs, and one that hangs can keep it waiting.
    std::thread([] {
        std::this_thread::sleep_for(kTerminalTime);
        std::_Exit(kFailed);
    }).detach();
    const ShownTerminal shown =
        showTerminal({answer->value("id"_L1).toInteger(), answer->value("started"_L1).toString(),
                      answer->value("place"_L1).toString()},
                     command.paths().cacheFolder(App::Watcher) + u"/terminal-tabs.json"_s);
    switch (shown.what) {
    case ShownTerminal::What::Tab:
        return kDone;
    case ShownTerminal::What::Window:
        printErrorLine(shown.why);
        return kExitOnlyWindow;
    case ShownTerminal::What::Nothing:
        break;
    }
    return command.failed(shown.why);
}

} // namespace

bool isWatcherCommand(const QString &command)
{
    static const QStringList all{u"terminal"_s,  u"start"_s,     u"stop"_s,       u"status"_s,
                                 u"pause"_s,     u"resume"_s,    u"install"_s,    u"skill"_s,
                                 u"uninstall"_s, u"summary"_s,   u"link"_s,       u"connect"_s,
                                 u"move"_s,      u"summarize"_s, u"collectors"_s, u"autostart"_s,
                                 u"open"_s};
    return all.contains(command);
}

int runWatcherCommand(const QString &program, const AppPaths &paths, const QStringList &arguments)
{
    if (arguments.value(0) == "autostart"_L1) {
        const auto autostart = systemAutostart(paths, App::Watcher);
        if (const auto old = oldSignIn(paths); old && autostart) {
            if (QString error; !moveSignIn(*old, *autostart, &error))
                printErrorLine(program + u": "_s + error);
        }
        // The headless package of Linux has no version with an icon.
        if (autostart && arguments.value(1) == "on"_L1 && !QFileInfo(trayProgram()).isFile()) {
            printErrorLine(program +
                           u": what starts when you sign in is the version with an icon, which is "
                           "not installed here. This one starts with the first session"_s);
            return kFailed;
        }
        const int code =
            runAutostartCommand(program, paths, App::Watcher, arguments, autostart.get());
        // A Watcher that runs does this itself. Here it counts when none does.
        if (code == kDone && autostart)
            setWatcherToStart(
                paths, autostart->state() == Autostart::State::On ? trayProgram() : QString(),
                nullptr);
        return code;
    }
    struct Known {
        QLatin1StringView name;
        std::function<int(Command &)> run;
    };
    const Known all[] = {
        {"start"_L1, start},
        {"stop"_L1, stop},
        {"status"_L1, status},
        {"pause"_L1, [](Command &command) { return pause(command, true); }},
        {"resume"_L1, [](Command &command) { return pause(command, false); }},
        {"install"_L1, [](Command &command) { return changeHooks(command, true); }},
        {"uninstall"_L1, [](Command &command) { return changeHooks(command, false); }},
        {"skill"_L1, skill},
        {"summary"_L1, summary},
        {"link"_L1, link},
        {"open"_L1, open},
        {"summarize"_L1, summarize},
        {"terminal"_L1, terminal},
    };
    // These take more than options.
    if (arguments.value(0) == "connect"_L1 && arguments.size() <= 2)
        return pairWithACollector(paths, arguments.value(1));
    if (arguments.value(0) == "move"_L1 && arguments.size() <= 2)
        return moveToACollector(paths, arguments.value(1));
    if (arguments.value(0) == "collectors"_L1) {
        if (const auto code = runCollectorsCommand(paths, arguments.sliced(1)))
            return *code;
        return wrongUsage(program, u"that is not how `collectors` is used"_s,
                          QLatin1StringView(kCollectorsUsage));
    }
    for (const Known &known : all) {
        if (arguments.value(0) == known.name) {
            Command command(program, paths, arguments);
            return known.run(command);
        }
    }
    return wrongUsage(program,
                      arguments.isEmpty() ? u"expected a command"_s
                                          : u"unknown command \"%1\""_s.arg(arguments.first()),
                      {});
}

} // namespace highraven
