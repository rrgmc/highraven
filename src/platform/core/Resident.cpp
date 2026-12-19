#include "platform/core/Resident.h"

#include "platform/core/Console.h"
#include "platform/core/StopSignals.h"

#include <highraven/Version.h>

#include <QCoreApplication>
#include <QDir>

namespace highraven
{

int runResident(const QString &program, const AppPaths &paths, InstanceLock::Result started,
                const QString &error)
{
    const QString folder = QDir::toNativeSeparators(paths.root());
    switch (started) {
    case InstanceLock::Result::AlreadyRunning:
        printErrorLine(QStringLiteral("%1: already running for %2").arg(program, folder));
        return 0;
    case InstanceLock::Result::Failed:
        printErrorLine(QStringLiteral("%1: %2").arg(program, error));
        return 1;
    case InstanceLock::Result::Taken:
        break;
    }

    const StopSignals stopSignals;
    QObject::connect(&stopSignals, &StopSignals::stopRequested, qApp, &QCoreApplication::quit);
    printLine(
        QStringLiteral("%1 %2: running for %3").arg(program, QLatin1String(kVersion), folder));
    return QCoreApplication::exec();
}

} // namespace highraven
