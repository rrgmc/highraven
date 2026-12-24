#include "platform/core/AppPaths.h"

#include "platform/core/SystemFolders.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSysInfo>
#include <QtEndian>

namespace highraven
{

namespace
{

constexpr AppPaths::Ports kDefaultPorts{47610, 47611, 47612};

// Test copies take theirs from 20000 to 29998: below every system's range for outgoing connections,
// and away from the default ones.
constexpr quint32 kFirstTestPort = 20000;
constexpr quint32 kTestPortSets = 3333;

QString folderName(App app)
{
    switch (app) {
    case App::Watcher:
        return QStringLiteral("watcher");
    case App::Collector:
        return QStringLiteral("collector");
    case App::Ui:
        break;
    }
    return QStringLiteral("ui");
}

// `path` with its links resolved, as far as it exists. So the answer is the same before and after
// the folder is made.
QString resolved(const QString &path)
{
    QString missing;
    QString existing = path;
    while (!QFileInfo::exists(existing)) {
        const QString parent = QFileInfo(existing).path();
        if (parent == existing)
            return path;
        missing = QLatin1Char('/') + QFileInfo(existing).fileName() + missing;
        existing = parent;
    }
    return QDir::cleanPath(QFileInfo(existing).canonicalFilePath() + missing);
}

} // namespace

AppPaths::AppPaths(const std::optional<QString> &dataFolder) : m_test(dataFolder.has_value())
{
    const QString folder = m_test ? *dataFolder : homeFolder() + QStringLiteral("/.highraven");
    m_root = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
}

AppPaths AppPaths::installedIn(const QString &root)
{
    AppPaths paths(root);
    paths.m_test = false;
    return paths;
}

QString AppPaths::dataFolder(App app) const
{
    return m_root + QLatin1Char('/') + folderName(app);
}

QString AppPaths::configFile(App app) const
{
    return dataFolder(app) + QStringLiteral("/config.json");
}

QString AppPaths::lockFile(App app) const
{
    return dataFolder(app) + QStringLiteral("/instance.lock");
}

QString AppPaths::cacheFolder(App app) const
{
    return m_root + QStringLiteral("/cache/") + folderName(app);
}

QString AppPaths::webFolder() const
{
    return dataFolder(App::Ui) + QStringLiteral("/web");
}

QString AppPaths::webCacheFolder() const
{
    return cacheFolder(App::Ui) + QStringLiteral("/web");
}

QString AppPaths::spoolFolder() const
{
    return m_root + QStringLiteral("/spool");
}

QString AppPaths::watcherEndpointFile() const
{
    return dataFolder(App::Watcher) + QStringLiteral("/endpoint.json");
}

QString AppPaths::collectorsFile() const
{
    return dataFolder(App::Watcher) + QStringLiteral("/collectors.json");
}

QString AppPaths::hookSettingsFile() const
{
    return dataFolder(App::Watcher) + QStringLiteral("/hook.json");
}

QString AppPaths::watcherStartFile() const
{
    return dataFolder(App::Watcher) + QStringLiteral("/start.json");
}

QString AppPaths::agentFoldersFile() const
{
    return dataFolder(App::Watcher) + QStringLiteral("/agent-folders.json");
}

QByteArray AppPaths::mark() const
{
    QString path = resolved(m_root);
    // Windows and macOS usually take "Folder" and "folder" for the same one.
    if (QSysInfo::kernelType() != QLatin1String("linux"))
        path = path.toLower();
    return QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256);
}

QString AppPaths::channelFile(App app) const
{
    return dataFolder(app) + QStringLiteral("/channel");
}

QString AppPaths::oldSocketName(App app) const
{
    return QStringLiteral("highraven-%1-%2").arg(folderName(app), folderMark());
}

QString AppPaths::folderMark() const
{
    return QString::fromLatin1(mark().left(8).toHex());
}

AppPaths::Ports AppPaths::ports() const
{
    if (!m_test)
        return kDefaultPorts;
    const quint32 set = qFromBigEndian<quint32>(mark().constData()) % kTestPortSets;
    const quint16 first = static_cast<quint16>(kFirstTestPort + set * 3);
    return {first, static_cast<quint16>(first + 1), static_cast<quint16>(first + 2)};
}

QString AppPaths::titled(const QString &name) const
{
    if (!m_test)
        return name;
    return QCoreApplication::translate("AppPaths", "%1 (test: %2)")
        .arg(name, QDir::toNativeSeparators(m_root));
}

QStringList AppPaths::arguments() const
{
    return m_test ? QStringList{QStringLiteral("--data"), m_root} : QStringList();
}

} // namespace highraven
