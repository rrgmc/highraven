#include "watcher/AccountIds.h"

#include "platform/core/SessionVariables.h"
#include "watcher/Agent.h"
#include "watcher/AgentEvent.h"
#include "watcher/AgentFolders.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/ClaudeProgram.h"
#include "watcher/Log.h"
#include "watcher/WatcherConfig.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString hashOf(const QStringList &parts)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(parts.join(u'\n').toUtf8(), QCryptographicHash::Sha256)
            .toHex()
            .first(32));
}

QString cleanPath(const QString &path)
{
    return path.isEmpty() ? path : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

QString usualFolder(const QString &agentName)
{
    const Agent *agent = agentNamed(agentName);
    return agent ? cleanPath(agent->foldersIn(QDir::homePath()).value(0)) : QString();
}

// "~/.claude", which says who is meant without the user's name.
QString shownFolder(const QString &path)
{
    const QString below = QDir::homePath() + u'/';
    return path.startsWith(below) ? u"~/"_s + path.sliced(below.size()) : path;
}

} // namespace

QString accountId(const QString &agent, const QString &email, const QString &organization)
{
    return hashOf({u"account"_s, agent, email.trimmed().toLower(), organization.toLower()});
}

AccountIds::AccountIds(const AppPaths &paths, const WatcherConfig &config, const Options &options,
                       QObject *parent)
    : QObject(parent), m_paths(paths), m_config(config), m_options(options)
{
}

AccountIds::~AccountIds() = default;

void AccountIds::start()
{
    const QString claude = claudeAgent().name();
    const QList<AgentFolder> noted = agentFolders(m_paths);
    for (const AgentFolder &folder : noted) {
        if (folder.agent != claude || !QFileInfo(folder.path).isDir())
            continue;
        // As its sessions name it: the usual one not at all.
        const bool isUsual = QFileInfo(folder.path) == QFileInfo(usualFolder(claude));
        Folder &found = folderOf(claude, isUsual ? QString() : folder.path);
        if (found.isAsked && !found.call)
            ask(found);
    }
}

AccountIds::Known AccountIds::of(const AgentEvent &read)
{
    if (read.appAccount) {
        return {accountId(read.event.agent, read.appAccount->email, read.appAccount->organization),
                read.appAccount->place};
    }
    Folder &folder = folderOf(read.event.agent, read.configFolder);
    const auto old =
        read.event.type == EventType::SessionStart ? m_options.oldAtStart : m_options.old;
    if (folder.isAsked && !folder.call &&
        (!folder.since.isValid() || folder.since.hasExpired(old.count())))
        ask(folder);
    return {folder.id, folder.id.isEmpty() ? QString() : folder.place, folder.check};
}

bool AccountIds::mayAsk(const QString &agent, const QString &configFolder)
{
    return folderOf(agent, configFolder).isAsked;
}

QList<AccountIds::Place> AccountIds::places() const
{
    QList<Place> places;
    for (const auto &[key, folder] : m_folders) {
        if (folder.isOurs && !folder.id.isEmpty())
            places.append({folder.agent, folder.given, folder.id});
    }
    // The same one each time, when two of them have one account.
    std::ranges::sort(places, {}, [](const Place &place) { return place.given; });
    return places;
}

void AccountIds::renew(const QString &agent, const QString &given, Done done)
{
    Folder &folder = folderOf(agent, given);
    if (!folder.isAsked) {
        done({folder.id, folder.place});
        return;
    }
    folder.waiting.push_back(std::move(done));
    if (!folder.call)
        ask(folder);
}

void AccountIds::tell(Folder &folder, const QString &id)
{
    const std::vector<Done> waiting = std::exchange(folder.waiting, {});
    for (const Done &done : waiting)
        done({id, folder.place});
}

AccountIds::Folder &AccountIds::folderOf(const QString &agent, const QString &configFolder)
{
    const QString given = cleanPath(configFolder);
    const auto [at, isNew] = m_folders.try_emplace((agent + u'\n' + given).toStdString());
    Folder &folder = at->second;
    if (!isNew)
        return folder;
    const QString usual = usualFolder(agent);
    folder.path = given.isEmpty() ? usual : given;
    folder.given = given;
    folder.place = shownFolder(folder.path);
    folder.agent = agent;
    // A hook's word is not enough to run a program on a folder: what it names must have been
    // chosen here, or be the usual one.
    const QList<AgentFolder> noted = agentFolders(m_paths);
    folder.isOurs = (!usual.isEmpty() && QFileInfo(folder.path) == QFileInfo(usual)) ||
                    std::any_of(noted.begin(), noted.end(), [&](const AgentFolder &one) {
                        return one.agent == agent && QFileInfo(one.path) == QFileInfo(folder.path);
                    });
    folder.isAsked = folder.isOurs && agent == claudeAgent().name() &&
                     (m_options.mayLookForClaude || !m_config.summaries.claude.isEmpty());
    if (!folder.isAsked)
        folder.id = hashOf({u"folder"_s, agent, m_config.machine, folder.path});
    return folder;
}

void AccountIds::ask(Folder &folder)
{
    folder.since.start();
    const QProcessEnvironment environment =
        m_options.environment ? *m_options.environment : environmentWithoutSession();
    QString error;
    const QString program = findClaude(m_config.summaries.claude, environment, &error);
    std::optional<ChildCommand> command;
    if (!program.isEmpty()) {
        // As the session has it: with the usual folder named, Claude Code looks for its sign-in in
        // another file than without.
        command = accountCommand(program, folder.given, environment, &error);
    }
    if (!command) {
        qCWarning(watcherLog).noquote() << "cannot ask for the account of" << folder.place
                                        << "- its folder stands for it:" << error;
        if (folder.id.isEmpty())
            folder.id = hashOf({u"folder"_s, claudeAgent().name(), m_config.machine, folder.path});
        tell(folder, {});
        return;
    }
    command->folder = m_paths.dataFolder(App::Watcher); // no project's settings are there
    command->limit = m_options.limit;
    folder.call = std::make_unique<ChildProcess>();
    connect(folder.call.get(), &ChildProcess::finished, this,
            [this, &folder](const ChildResult &result) { take(folder, result); });
    folder.call->start(*command);
}

void AccountIds::take(Folder &folder, const ChildResult &result)
{
    folder.call.release()->deleteLater(); // this is its own signal
    folder.since.start();
    // Its exit code says whether anyone is signed in, so the output decides.
    std::optional<ClaudeAccount> account;
    if (result.end == ChildResult::End::Exited) {
        QString why;
        account = accountIn(result.output, &why);
        folder.check.expect(Reading::Account, account.has_value(), why);
    }
    if (!account) {
        qCWarning(watcherLog).noquote()
            << "Claude Code did not say which account" << folder.place << "has";
    } else if (!account->email.isEmpty()) {
        folder.id = accountId(claudeAgent().name(), account->email, account->organization);
    } else if (account->isSignedIn || folder.id.isEmpty()) {
        // A key, or nobody just now: then what was known still counts.
        folder.id = hashOf({u"folder"_s, claudeAgent().name(), m_config.machine, folder.path});
    }
    tell(folder, account && account->isSignedIn ? folder.id : QString());
    emit answered();
}

} // namespace highraven
