#include "platform/core/ChildProcess.h"
#include "platform/core/LaunchAgentAutostart.h"
#include "platform/core/SystemFolders.h"

#include <unistd.h>

namespace highraven
{

std::unique_ptr<Autostart> makeAutostart(const AutostartEntry &entry)
{
    const QString home = homeFolder();
    const LaunchAgentAutostart::Options options{
        .folder = home + QStringLiteral("/Library/LaunchAgents"), .home = home, .user = getuid()};
    return std::make_unique<LaunchAgentAutostart>(entry, options, [](const QStringList &arguments) {
        ChildCommand command;
        command.program = QStringLiteral("/bin/launchctl");
        command.arguments = arguments;
        const ChildResult result = runChild(command);
        return LaunchAgentAutostart::Answer{result.succeeded(),
                                            QString::fromUtf8(result.output + result.errorOutput)};
    });
}

} // namespace highraven
