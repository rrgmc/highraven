#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The apps that keep files. A tray program and its headless twin are one app.
enum class App { Watcher, Collector, Ui };

// Where every app keeps its files, and the names and ports that only one copy may hold.
//
// All of it hangs from one folder, the root: .highraven in the home folder, or the folder given
// with
// --data (the test mode). So a test copy shares nothing with the installed one. Ask this class for
// every path: never QStandardPaths, and never a QSettings made without a file name.
//
// The hook has a copy of its own of the part it needs, without Qt (hook/HookPaths.h).
class AppPaths
{
public:
    struct Ports {
        quint16 discovery; // UDP
        quint16 collector; // TCP
        quint16 watcher;   // TCP, loopback only
    };

    // `dataFolder` is what --data gave, or nothing for the installed copy.
    explicit AppPaths(const std::optional<QString> &dataFolder = std::nullopt);

    // An installed copy that keeps its files in `root`, in place of the home folder: the one that
    // runs as a Windows service. It has the default ports.
    static AppPaths installedIn(const QString &root);

    bool isTest() const { return m_test; }
    // Absolute and clean, with forward slashes.
    QString root() const { return m_root; }

    // An app's own folder, and the files in it that other parts look for by name.
    QString dataFolder(App app) const;
    QString configFile(App app) const;
    QString lockFile(App app) const;
    // What an app can make again: deleting it loses nothing.
    QString cacheFolder(App app) const;

    // The web folders of the UI, with the sign-ins of the pages that it shows, and what it keeps of
    // those pages to load them faster (web/WebProfiles.h).
    QString webFolder() const;
    QString webCacheFolder() const;

    // The events that the hook could not hand over, one file each.
    QString spoolFolder() const;
    // The port and the token of the running Watcher, for the hook (docs/watcher.md).
    QString watcherEndpointFile() const;
    // Which program hooks start in its place when it does not run (watcher/WatcherStart.h).
    QString watcherStartFile() const;
    // What hooks must know before anything else: whether they are to do nothing
    // (watcher/TrackingPause.h).
    QString hookSettingsFile() const;
    // The agents' config folders that our hooks and our skill went to (watcher/AgentFolders.h).
    QString agentFoldersFile() const;

    // The collectors that this computer is paired with, with the tokens for them. Watcher and the
    // UI share it (paired/PairedList.h).
    QString collectorsFile() const;

    // Says how to reach the app that runs (platform/channel/Channel.h).
    QString channelFile(App app) const;
    // The name of an app's QLocalServer up to 1.0.0. The whole machine shares such names, and any
    // user could take one first. Only for reaching a program of then that still runs.
    QString oldSocketName(App app) const;
    // Tells this root from any other, whatever way its path is written, for a name that the whole
    // machine shares: 16 characters.
    QString folderMark() const;
    // 47610 to 47612, or for a test copy three ports of its own below 30000, always the same ones
    // for the same folder.
    Ports ports() const;

    // "High Raven", or "High Raven (test: <folder>)", for titles and tray tooltips.
    QString titled(const QString &name) const;
    // The arguments that make another of our programs use the same root.
    QStringList arguments() const;

private:
    QByteArray mark() const;

    QString m_root;
    bool m_test;
};

} // namespace highraven
