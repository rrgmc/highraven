#include "tray/CollectorProcess.h"

#include "platform/core/ServiceControl.h"

#include <windows.h>

namespace highraven
{

// A hidden console of its own, and a process group of its own, so that a Ctrl+Break for the app
// does not reach it. Windows ends no child with its parent.
void prepareCollectorProcess(QProcess &process)
{
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;
    });
}

bool hasCollectorService(const AppPaths &paths)
{
    QString error;
    return systemServices()->find(collectorServiceName(paths), &error).has_value();
}

} // namespace highraven
