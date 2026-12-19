#include "platform/core/SystemFolders.h"
#include "platform/core/XdgAutostart.h"

namespace highraven
{

std::unique_ptr<Autostart> makeAutostart(const AutostartEntry &entry)
{
    QString settings = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!settings.startsWith(u'/')) // the specification ignores a relative one
        settings = homeFolder() + QStringLiteral("/.config");
    return std::make_unique<XdgAutostart>(entry, settings + QStringLiteral("/autostart"));
}

} // namespace highraven
