#include "headless/CollectorParts.h"

#include "platform/core/AppPaths.h"
#include "tray/CollectorRole.h"
#include "watcher/TrackingPause.h"

#include <QFile>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

bool hasAgentsToWatch(const AppPaths &paths)
{
    // Not the folder itself: a look whether that part runs makes it.
    const QStringList signs{paths.agentFoldersFile(), paths.collectorsFile(),
                            paths.configFile(App::Watcher), paths.spoolFolder()};
    return std::any_of(signs.begin(), signs.end(),
                       [](const QString &sign) { return QFile::exists(sign); });
}

CollectorParts partsToRun(const AppPaths &paths)
{
    const bool hasAgents = hasAgentsToWatch(paths);
    const CollectorRoleFile file = readCollectorRole(paths);
    const bool hasBoard = QFile::exists(paths.configFile(App::Collector)) ||
                          QFile::exists(paths.dataFolder(App::Collector) + u"/collector.db"_s);
    CollectorParts parts;
    parts.storing = file.stated ? file.role != CollectorRole::Off : hasBoard || !hasAgents;
    parts.watching = !parts.storing || (hasAgents && !isTrackingPaused(paths));
    return parts;
}

std::optional<CollectorParts> partNamed(const QString &word)
{
    if (word == "watching"_L1)
        return CollectorParts{.watching = true};
    if (word == "storing"_L1)
        return CollectorParts{.storing = true};
    return std::nullopt;
}

} // namespace highraven
