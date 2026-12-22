#pragma once

#include <QList>
#include <QString>

namespace highraven
{

class AppPaths;

// A config folder of an agent: each of its accounts can have one.
struct AgentFolder {
    QString agent; // "claude"
    QString path;

    friend bool operator==(const AgentFolder &, const AgentFolder &) = default;
};

// The folders that have had our hooks or our skill. Who removes High Raven has to take them out of
// every one: a hook whose program is gone shows an error in every session.
QList<AgentFolder> agentFolders(const AppPaths &paths);

// Notes one more. On failure gives false and says why in `error`.
bool noteAgentFolder(const AppPaths &paths, const AgentFolder &folder, QString *error);

// Makes the list when there is none yet: the user has been asked.
void startAgentFolders(const AppPaths &paths);

} // namespace highraven
