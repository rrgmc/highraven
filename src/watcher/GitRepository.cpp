#include "watcher/GitRepository.h"

#include "watcher/OutsideFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <optional>

namespace highraven
{

namespace
{

// .git, HEAD, commondir and the files of refs are one short line.
constexpr qint64 kMaxFile = 4096;
constexpr int kMaxLinks = 5;
// packed-refs has a line for each branch and tag: this is half a million of them.
constexpr qint64 kMaxPacked = 64 * 1024 * 1024;

bool isCommit(const QString &text)
{
    return (text.size() == 40 || text.size() == 64) &&
           std::all_of(text.cbegin(), text.cend(), [](QChar c) {
               return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f') ||
                      (c >= u'A' && c <= u'F');
           });
}

// The first line of a small file of git, or nothing.
std::optional<QString> readLine(const QString &path)
{
    QFile file(path);
    if (!openFile(file))
        return std::nullopt;
    const QByteArray content = file.read(kMaxFile + 1);
    if (content.isEmpty() || content.size() > kMaxFile)
        return std::nullopt;
    const qsizetype end = content.indexOf('\n');
    return QString::fromUtf8(end < 0 ? content : content.first(end)).trimmed();
}

// What follows `name` in a line, or nothing.
std::optional<QString> valueOf(const QString &line, QLatin1StringView name)
{
    if (!line.startsWith(name))
        return std::nullopt;
    return line.sliced(name.size()).trimmed();
}

QString joined(const QString &folder, const QString &path)
{
    const QString clean = QDir::fromNativeSeparators(path);
    return QDir::cleanPath(QDir::isAbsolutePath(clean) ? clean : folder + u'/' + clean);
}

struct GitFolders {
    QString own;    // where HEAD is
    QString common; // the main repository's, where the branches are
};

// Nothing also when its files lead to another server (OutsideFiles.h): the repository may be a
// stranger's, and so what they say.
std::optional<GitFolders> foldersOf(const QString &repository)
{
    GitFolders folders;
    folders.own = repository + QStringLiteral("/.git");
    const QFileInfo info(folders.own);
    if (info.isFile()) {
        const auto folder =
            valueOf(readLine(folders.own).value_or(QString()), QLatin1StringView("gitdir:"));
        if (!folder)
            return std::nullopt;
        folders.own = joined(repository, *folder);
        if (isElsewhere(folders.own, {repository}))
            return std::nullopt;
    } else if (!info.isDir()) {
        return std::nullopt;
    }
    const QString common = readLine(folders.own + QStringLiteral("/commondir")).value_or(QString());
    folders.common = common.isEmpty() ? folders.own : joined(folders.own, common);
    if (isElsewhere(folders.common, {repository}))
        return std::nullopt;
    return folders;
}

QString packedCommit(const QString &folder, const QString &reference)
{
    QFile file(folder + QStringLiteral("/packed-refs"));
    if (!openFile(file))
        return {};
    const QByteArray name = ' ' + reference.toUtf8();
    while (!file.atEnd() && file.pos() < kMaxPacked) {
        const QByteArray line = file.readLine(kMaxFile).trimmed();
        if (!line.startsWith('#') && !line.startsWith('^') && line.endsWith(name)) {
            const QString commit = QString::fromLatin1(line.chopped(name.size()));
            if (isCommit(commit))
                return commit.toLower();
        }
    }
    return {};
}

QString commitOf(const GitFolders &folders, QString reference)
{
    for (int i = 0; i < kMaxLinks; ++i) {
        if (!reference.startsWith(QLatin1StringView("refs/")) ||
            reference.contains(QLatin1StringView("..")))
            return {};
        auto line = readLine(folders.common + u'/' + reference);
        if (!line)
            line = readLine(folders.own + u'/' + reference);
        if (!line)
            return packedCommit(folders.common, reference);
        const auto next = valueOf(*line, QLatin1StringView("ref:"));
        if (!next)
            return isCommit(*line) ? line->toLower() : QString();
        reference = *next;
    }
    return {};
}

QString nameOf(const QString &folder)
{
    return folder.sliced(folder.lastIndexOf(u'/') + 1);
}

// Without regard to case, which some file systems have and some have not.
bool isWithin(const QString &path, const QString &folder)
{
    const QString start = folder.endsWith(u'/') ? folder : folder + u'/';
    return path.compare(folder, Qt::CaseInsensitive) == 0 ||
           path.startsWith(start, Qt::CaseInsensitive);
}

} // namespace

QString repositoryOf(const QString &path)
{
    QString folder = QDir::cleanPath(path);
    while (!folder.isEmpty()) {
        if (isRepository(folder))
            return folder;
        const QString parent = QFileInfo(folder).path();
        if (parent == folder)
            break;
        folder = parent;
    }
    return {};
}

bool isRepository(const QString &folder)
{
    return QFileInfo::exists(folder + QStringLiteral("/.git"));
}

bool leadsElsewhere(const QString &repository)
{
    return isRepository(repository) && !foldersOf(repository);
}

bool isWorktree(const QString &repository)
{
    const auto folders = foldersOf(repository);
    return folders && folders->own != folders->common;
}

bool isSameRepository(const QString &repository, const QString &other)
{
    const auto folders = foldersOf(repository);
    const auto others = foldersOf(other);
    return folders && others && folders->common.compare(others->common, Qt::CaseInsensitive) == 0;
}

GitHead readHead(const QString &repository)
{
    const auto folders = foldersOf(repository);
    const auto line = folders ? readLine(folders->own + QStringLiteral("/HEAD")) : std::nullopt;
    if (!line)
        return {};
    const auto reference = valueOf(*line, QLatin1StringView("ref:"));
    if (!reference)
        return {{}, isCommit(*line) ? line->toLower() : QString()};
    // refs/heads/.invalid stands in a repository that keeps its branches in another way (reftable).
    const auto branch = valueOf(*reference, QLatin1StringView("refs/heads/"));
    return {branch && *branch != u".invalid" ? *branch : QString(), commitOf(*folders, *reference)};
}

QString repositoryName(const QString &repository)
{
    const QString clean = QDir::cleanPath(repository);
    const auto folders = foldersOf(clean);
    QString folder = folders ? folders->common : clean;
    if (nameOf(folder) == u".git")
        folder = QFileInfo(folder).path();
    QString name = nameOf(folder);
    if (name.endsWith(QLatin1StringView(".git")))
        name.chop(4);
    return name;
}

QString relativeRepository(const QString &repository, const QString &folder, const QString &nearest)
{
    const QString path = QDir::cleanPath(repository);
    if (folder.isEmpty())
        return nameOf(path);
    const QString from = QDir::cleanPath(folder);
    if (isWithin(from, path)) {
        const bool isOwn = path.compare(QDir::cleanPath(nearest), Qt::CaseInsensitive) == 0;
        return isOwn ? QStringLiteral(".") : nameOf(path);
    }
    if (isWithin(path, from))
        return path.sliced(from.endsWith(u'/') ? from.size() : from.size() + 1);
    return nameOf(path);
}

} // namespace highraven
