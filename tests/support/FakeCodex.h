#pragma once

#include "support/TestGuard.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcessEnvironment>

namespace highraven::testing
{

// Puts tests/watcher/fake_codex into `folder` as `codex`, to be found before a real one, which a
// test must never run. What it answers is in `folder` too.
inline void addFakeCodex(const QString &folder, QProcessEnvironment &environment)
{
    environment.insert(QStringLiteral("PATH"), QDir::toNativeSeparators(folder + u"/bin") +
                                                   QDir::listSeparator() +
                                                   environment.value(QStringLiteral("PATH")));
    environment.insert(QStringLiteral("FAKE_CODEX_FOLDER"), folder);
}
inline bool putFakeCodex(const QString &folder, QProcessEnvironment &environment)
{
#ifdef Q_OS_WIN
    const QString suffix = QStringLiteral(".exe");
#else
    const QString suffix;
#endif
    const QString bin = folder + QStringLiteral("/bin");
    addFakeCodex(folder, environment);
    return QDir().mkpath(bin) && QFile::copy(QCoreApplication::applicationDirPath() +
                                                 QStringLiteral("/fake_codex") + suffix,
                                             bin + QStringLiteral("/codex") + suffix);
}

// The same for what this program itself starts.
inline bool putFakeCodex(const QString &folder)
{
    guardPrograms();
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const bool isThere = putFakeCodex(folder, environment);
    for (const char *name : {"PATH", "FAKE_CODEX_FOLDER"})
        qputenv(name, environment.value(QLatin1String(name)).toLocal8Bit());
    return isThere;
}

} // namespace highraven::testing
