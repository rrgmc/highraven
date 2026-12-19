#pragma once

#include <QString>

namespace highraven
{

class AppPaths;

// Which program a hook or `start` starts when Reporter does not run. With a logon entry it is the
// one of the entry, so that the same program runs however it was started: reporter/start.json names
// it, for the hook, which has no time to ask the system. Without one it is the headless Reporter,
// and on macOS the version with an icon, which alone shows notifications there.

// Writes the program's name down, or with an empty one removes the file.
bool setReporterToStart(const AppPaths &paths, const QString &program, QString *error);

QString reporterToStart(const AppPaths &paths);

// Starts it, detached from whatever this runs in.
bool startReporter(const AppPaths &paths, QString *error);

} // namespace highraven
