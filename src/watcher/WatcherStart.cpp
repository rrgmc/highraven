#include "watcher/WatcherStart.h"

#include "platform/core/AppPaths.h"
#include "platform/core/DetachedStart.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "platform/core/Programs.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kHeadless = u"highraven-collector"_s;

} // namespace

bool setWatcherToStart(const AppPaths &paths, const QString &program, QString *error)
{
    const QString path = paths.watcherStartFile();
    if (program.isEmpty()) {
        QFile file(path);
        if (!file.exists() || file.remove())
            return true;
        if (error)
            *error = file.errorString();
        return false;
    }
    return ensurePrivateFolder(paths.dataFolder(App::Watcher), error) &&
           writePrivateFile(
               path,
               QJsonDocument(QJsonObject{{"program"_L1, program}}).toJson(QJsonDocument::Compact),
               error);
}

// The hook decides the same (apps/highraven-hook/hook.cpp).
QString watcherToStart(const AppPaths &paths)
{
    QFile file(paths.watcherStartFile());
    if (file.open(QIODevice::ReadOnly)) {
        const QString program = QJsonDocument::fromJson(file.readAll())["program"_L1].toString();
        if (QFileInfo(program).isAbsolute() && QFileInfo(program).isFile())
            return program;
    }
#ifdef Q_OS_MACOS
    if (const QString tray = trayProgram(); QFileInfo::exists(tray))
        return tray;
#endif
    return programFile(kHeadless);
}

bool startWatcher(const AppPaths &paths, QString *error, bool only)
{
    const QString program = watcherToStart(paths);
    QStringList arguments = paths.arguments();
    if (QFileInfo(program).completeBaseName() == kHeadless)
        arguments << (only ? QStringList{u"run"_s, u"watching"_s} : QStringList{u"run"_s});
    return ensurePrivateFolder(paths.dataFolder(App::Watcher), error) &&
           startDetached(program, arguments, paths.root(), error);
}

} // namespace highraven
