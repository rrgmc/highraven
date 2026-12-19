#include "reporter/ReporterStart.h"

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

const QString kHeadless = u"highraven-reporter"_s;

} // namespace

bool setReporterToStart(const AppPaths &paths, const QString &program, QString *error)
{
    const QString path = paths.reporterStartFile();
    if (program.isEmpty()) {
        QFile file(path);
        if (!file.exists() || file.remove())
            return true;
        if (error)
            *error = file.errorString();
        return false;
    }
    return ensurePrivateFolder(paths.dataFolder(App::Reporter), error) &&
           writePrivateFile(
               path,
               QJsonDocument(QJsonObject{{"program"_L1, program}}).toJson(QJsonDocument::Compact),
               error);
}

// The hook decides the same (apps/highraven-hook/hook.cpp).
QString reporterToStart(const AppPaths &paths)
{
    QFile file(paths.reporterStartFile());
    if (file.open(QIODevice::ReadOnly)) {
        const QString program = QJsonDocument::fromJson(file.readAll())["program"_L1].toString();
        if (QFileInfo(program).isFile())
            return program;
    }
#ifdef Q_OS_MACOS
    if (const QString tray = trayProgram(App::Reporter); QFileInfo::exists(tray))
        return tray;
#endif
    return programFile(kHeadless);
}

bool startReporter(const AppPaths &paths, QString *error)
{
    const QString program = reporterToStart(paths);
    QStringList arguments = paths.arguments();
    if (QFileInfo(program).completeBaseName() == kHeadless)
        arguments.append(u"run"_s);
    return ensurePrivateFolder(paths.root(), error) &&
           startDetached(program, arguments, paths.root(), error);
}

} // namespace highraven
