#include "collector/ServiceCommand.h"

#include "platform/core/Console.h"

namespace highraven
{

using namespace Qt::StringLiterals;

int runServiceCommand(const QString &program, const AppPaths &, const QStringList &)
{
    printErrorLine(program + u": \"service\" is for Windows. On Linux, use a systemd unit that "
                             "starts \"highraven-collector run\"; on macOS, \"autostart on\""_s);
    return 1;
}

bool isServiceRunning(const AppPaths &)
{
    return false;
}

} // namespace highraven
