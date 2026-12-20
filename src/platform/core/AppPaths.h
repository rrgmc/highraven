#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The apps that keep files. A tray program and its headless twin are one app.
enum class App { Reporter, Collector, Ui };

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
        quint16 reporter;  // TCP, loopback only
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

    // The events that the hook could not hand over, one file each.
    QString spoolFolder() const;
    // The port and the token of the running Reporter, for the hook (docs/reporter.md).
    QString reporterEndpointFile() const;
    // Which program hooks start in its place when it does not run (reporter/ReporterStart.h).
    QString reporterStartFile() const;
    // What hooks must know before anything else: whether they are to do nothing
    // (reporter/TrackingPause.h).
    QString hookSettingsFile() const;
    // The agents' config folders that our hooks and our skill went to (reporter/AgentFolders.h).
    QString agentFoldersFile() const;

    // The collectors that this computer is paired with, with the tokens for them. Reporter and the
    // UI share it (paired/PairedList.h).
    QString collectorsFile() const;

    // The name of an app's QLocalServer. The whole machine shares such names, so it holds a mark
    // made from the root, which is different for every user and every --data folder.
    QString socketName(App app) const;
    // 47610 to 47612, or for a test copy three ports of its own below 30000, always the same ones
    // for the same folder.
    Ports ports() const;

    // "High Raven", or "High Raven (test: <folder>)", for titles and tray tooltips.
    QString titled(const QString &name) const;
    // The arguments that make another of our programs use the same root.
    QStringList arguments() const;

private:
    // Tells this root from any other, whatever way its path is written.
    QByteArray mark() const;

    QString m_root;
    bool m_test;
};

} // namespace highraven
