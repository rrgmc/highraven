#include "platform/core/SystemFolders.h"
#include "watcher/ClaudeDesktop.h"

namespace highraven
{

QStringList claudeAppPlaces()
{
    return {homeFolder() + QStringLiteral("/Library/Application Support")};
}

} // namespace highraven
