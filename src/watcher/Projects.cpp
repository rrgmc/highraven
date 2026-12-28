#include "watcher/Projects.h"

#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/PrivateWrite.h"
#include "platform/core/SignInPath.h"
#include "watcher/Agent.h"
#include "watcher/GitRepository.h"
#include "watcher/Log.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>

namespace highraven
{

namespace
{

using namespace std::chrono_literals;

constexpr auto kGitTime = 2s;
constexpr auto kAskAgain = 24h;
constexpr auto kForget = 24h * 30;
// A folder without a remote can get one soon after, and a slow git can recover.
constexpr auto kAskAgainWithout = 10min;
constexpr auto kAskAgainFailed = 1min;

// The path of a remote without .git, a query and the slashes around it.
QString cleanRemotePath(QString path)
{
    static const QRegularExpression query(QStringLiteral("[?#]"));
    if (const qsizetype end = path.indexOf(query); end >= 0)
        path.truncate(end);
    while (path.startsWith(u'/'))
        path.remove(0, 1);
    while (path.endsWith(u'/'))
        path.chop(1);
    if (path.endsWith(QLatin1StringView(".git")))
        path.chop(4);
    return path;
}

QString withoutPort(const QString &host)
{
    const qsizetype colon = host.lastIndexOf(u':');
    if (colon < 0 || host.indexOf(u']', colon) >= 0) // an IPv6 address
        return host;
    const QStringView port = QStringView(host).sliced(colon + 1);
    const bool digits =
        std::all_of(port.begin(), port.end(), [](QChar c) { return c >= u'0' && c <= u'9'; });
    return digits ? host.first(colon) : host;
}

// Whether a folder is there and in no repository, as after its .git was deleted. False for a folder
// that is gone itself, as a worktree is when its work is merged.
bool isOutsideRepositories(const QString &folder)
{
    return QFileInfo(folder).isDir() && repositoryOf(folder).isEmpty();
}

} // namespace

QString projectFromRemote(const QString &url)
{
    QString path = url.trimmed();
    if (const qsizetype scheme = path.indexOf(QLatin1StringView("://")); scheme >= 0) {
        const qsizetype start = path.indexOf(u'/', scheme + 3);
        if (start < 0)
            return {};
        path = path.sliced(start);
    } else if (const qsizetype colon = path.indexOf(u':'); colon >= 0) {
        path = path.sliced(colon + 1); // git@host:example/shop
    }
    const QStringList parts = cleanRemotePath(path).split(u'/');
    if (parts.size() < 2)
        return {};
    const QString name = parts[parts.size() - 2] + u'/' + parts.last();
    return name.contains(u'@') ? QString() : name; // a piece of a password with a slash in it
}

QString repositoryFromRemote(const QString &url)
{
    const QString text = url.trimmed();
    if (text.contains(u'\\'))
        return {}; // a path on Windows
    QString host;
    QString path;
    bool web = false;
    if (const qsizetype end = text.indexOf(QLatin1StringView("://")); end >= 0) {
        const QString scheme = text.first(end).toLower();
        web = scheme == u"http" || scheme == u"https";
        const qsizetype slash = text.indexOf(u'/', end + 3);
        if (scheme == u"file" || slash < 0)
            return {};
        host = text.sliced(end + 3, slash - end - 3);
        path = text.sliced(slash + 1);
    } else {
        const qsizetype colon = text.indexOf(u':'); // [user@]host:path
        if (colon < 0 || text.first(colon).contains(u'/'))
            return {};
        host = text.first(colon);
        path = text.sliced(colon + 1);
    }
    host = host.sliced(host.lastIndexOf(u'@') + 1);
    if (!web) // an ssh port does not say where the web page is
        host = withoutPort(host);
    host = host.toLower();
    path = cleanRemotePath(path);
    if (host.size() < 2 || path.contains(u'@')) // C:/shop, or a piece of a password
        return {};
    const QStringList parts = path.split(u'/', Qt::SkipEmptyParts);
    return parts.size() < 2 ? QString() : host + u'/' + parts.join(u'/');
}

QString projectFromFolder(const QString &folder)
{
    const QString clean = QDir::cleanPath(folder);
    if (const QString repository = repositoryOf(clean); !repository.isEmpty()) {
        if (const QString name = repositoryName(repository); !name.isEmpty())
            return name;
    }
    const QList<const Agent *> agents = allAgents(); // any of them can work in another's worktree
    for (const Agent *agent : agents) {
        if (const QString name = agent->projectOfWorktree(clean); !name.isEmpty())
            return name;
    }
    const QString name = clean.section(u'/', -1);
    return name.isEmpty() ? clean : name; // the root has no name
}

std::optional<QString> askForRemote(const QString &folder)
{
    return askForRemoteWithin(folder, kGitTime);
}

std::optional<QString> askForRemoteWithin(const QString &folder, std::chrono::milliseconds limit)
{
    // git would follow it to a server that the repository chose.
    if (leadsElsewhere(repositoryOf(folder)))
        return QString();
    // Looked up here: the system's own search can take one from the folder itself. Each time, on
    // the PATH of a new sign-in too, as git may have been installed since Watcher started.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("PATH"),
                       withSignInPath(environment.value(QStringLiteral("PATH"))));
    const QString git = QStandardPaths::findExecutable(
        QStringLiteral("git"),
        environment.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts));
    if (git.isEmpty())
        return QString();
    ChildCommand command;
    command.program = git;
    command.arguments = {QStringLiteral("-C"), QDir::toNativeSeparators(folder),
                         QStringLiteral("remote"), QStringLiteral("get-url"),
                         QStringLiteral("origin")};
    command.limit = limit;
    command.environment = environment;
    // These would make it answer for another repository, such as when a session that was started
    // by a git hook has started Watcher, or run other programs.
    const QStringList names = command.environment->keys();
    for (const QString &name : names) {
        if (name.startsWith(QLatin1StringView("GIT_"), Qt::CaseInsensitive))
            command.environment->remove(name);
    }
    const ChildResult result = runChild(command);
    if (result.end != ChildResult::End::Exited)
        return std::nullopt;
    return result.exitCode == 0 ? QString::fromUtf8(result.output).trimmed() : QString();
}

Projects::Projects(const AppPaths &paths, AskForRemote ask)
    : m_file(paths.dataFolder(App::Watcher) + QStringLiteral("/projects.json")),
      m_ask(std::move(ask))
{
    load();
}

Project Projects::of(const QString &folder, const QDateTime &now)
{
    if (const auto project = known(folder, now))
        return *project;
    return remember(folder, m_ask(folder), now);
}

std::optional<Project> Projects::known(const QString &folder, const QDateTime &now)
{
    const QString key = QDir::cleanPath(folder);
    if (const auto other = m_others.constFind(key); other != m_others.constEnd()) {
        if (now < other->until)
            return other->project;
        m_others.erase(other);
    }
    const auto entry = m_entries.find(key);
    if (entry == m_entries.end())
        return std::nullopt;
    const auto age = now - entry->checked;
    if (age >= kAskAgain || (age >= kAskAgainWithout && isOutsideRepositories(key)))
        return std::nullopt;
    if (now - entry->used > 1h) { // close enough to know which ones to forget
        entry->used = now;
        save(now);
    }
    return entry->project;
}

Project Projects::remember(const QString &folder, const std::optional<QString> &remote,
                           const QDateTime &now)
{
    const QString key = QDir::cleanPath(folder);
    if (const QString name = projectFromRemote(remote.value_or(QString())); !name.isEmpty()) {
        const Project project{name, repositoryFromRemote(*remote)};
        m_others.remove(key);
        m_entries.insert(key, {project, now, now});
        save(now);
        return project;
    }
    // Without a remote now, the name that it once gave is still the better one, unless its
    // repository was deleted and the folder is used for something else.
    if (remote && isOutsideRepositories(key) && m_entries.remove(key))
        save(now);
    Project project;
    if (const auto entry = m_entries.find(key); entry != m_entries.end()) {
        entry->used = now;
        project = entry->project;
    } else if (remote) {
        project.name = projectFromFolder(key);
    }
    m_others.insert(key, {project, remote ? now + kAskAgainWithout : now + kAskAgainFailed});
    return project;
}

void Projects::load()
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject folders =
        QJsonDocument::fromJson(file.readAll()).object()[u"folders"].toObject();
    for (auto folder = folders.begin(); folder != folders.end(); ++folder) {
        const QJsonObject object = folder->toObject();
        const auto time = [&](QStringView name) {
            return QDateTime::fromString(object[name].toString(), Qt::ISODate);
        };
        const Entry entry{{object[u"project"].toString(), object[u"repository"].toString()},
                          time(u"checked_at"),
                          time(u"used_at")};
        if (!entry.project.name.isEmpty() && entry.checked.isValid() && entry.used.isValid())
            m_entries.insert(folder.key(), entry);
    }
}

void Projects::save(const QDateTime &now)
{
    m_entries.removeIf([&](const auto &entry) { return now - entry->used > kForget; });
    QJsonObject folders;
    for (auto entry = m_entries.cbegin(); entry != m_entries.cend(); ++entry) {
        folders[entry.key()] = QJsonObject{
            {QStringLiteral("project"), entry->project.name},
            {QStringLiteral("repository"), entry->project.repository},
            {QStringLiteral("checked_at"), entry->checked.toUTC().toString(Qt::ISODate)},
            {QStringLiteral("used_at"), entry->used.toUTC().toString(Qt::ISODate)},
        };
    }
    const QJsonDocument document(QJsonObject{{QStringLiteral("folders"), folders}});
    QString error;
    if (!writePrivateFile(m_file, document.toJson(), &error))
        qCWarning(watcherLog) << "The projects cannot be written down:" << error;
}

} // namespace highraven
