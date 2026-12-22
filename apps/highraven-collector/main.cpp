#include "headless/CollectorProgram.h"
#include "platform/core/AppPaths.h"
#include "platform/core/Console.h"
#include "platform/core/OldNames.h"
#include "platform/core/StartOptions.h"
#include "secure/Tls.h"

#include <QCoreApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QString program = QStringLiteral("highraven-collector");
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(program, collectorProgramUsage()))
        return *code;
    // Before anything is started for it.
    if (options.rest.isEmpty())
        return wrongUsage(program, QStringLiteral("expected a command"), collectorProgramUsage());

    const QCoreApplication application(argc, argv);
    if (!useSystemTls()) {
        printErrorLine(program + QStringLiteral(": this system has no TLS that Qt can use"));
        return 1;
    }
    const AppPaths paths(options.dataFolder);
    // "skill" only prints, or writes to an agent's folder: a setup asks it whether this version
    // runs here, while the old one still does.
    const bool needsFolders = options.rest.first() != QStringLiteral("skill");
    if (QString error; needsFolders && !moveOldFolders(paths, &error)) {
        printErrorLine(program + QStringLiteral(": ") + error);
        return 1;
    }
    return runCollectorProgram(program, paths, options.rest);
}
