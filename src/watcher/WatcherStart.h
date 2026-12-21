#pragma once

#include <QString>

namespace highraven
{

class AppPaths;

// Which program a hook or `start` starts when Watcher does not run. With a logon entry it is the
// one of the entry, so that the same program runs however it was started: watcher/start.json names
// it, for the hook, which has no time to ask the system. Without one it is the headless Watcher,
// and on macOS the version with an icon, so that the user sees that it runs.

// Writes the program's name down, or with an empty one removes the file.
bool setWatcherToStart(const AppPaths &paths, const QString &program, QString *error);

QString watcherToStart(const AppPaths &paths);

// Starts it, detached from whatever this runs in. The headless program then stores the board too
// where this computer does, unless `only` this part is wanted.
bool startWatcher(const AppPaths &paths, QString *error, bool only = false);

} // namespace highraven
