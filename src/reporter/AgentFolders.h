#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

class AppPaths;

// The agents' config folders that have had our hooks or our skill. Who removes High Raven has to
// take them out of every one: a hook whose program is gone shows an error in every session.
QStringList agentFolders(const AppPaths &paths);

// Notes one more. On failure gives false and says why in `error`.
bool noteAgentFolder(const AppPaths &paths, const QString &folder, QString *error);

// Makes the list when there is none yet: the user has been asked.
void startAgentFolders(const AppPaths &paths);

} // namespace highraven
