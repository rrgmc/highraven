#pragma once

#include "watcher/AgentFolders.h"
#include "watcher/AgentHooks.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace highraven
{

class AppPaths;

// The agents' config folders on this computer, one for each account, and what they have of ours:
// the hooks, and with them the skills and the mod where the agent takes them. For the commands and
// for the dialog, which do the same. All of it reads and writes files, and none of it needs an
// event loop. Every AgentFolder given here has to name an agent that is known.

struct AgentAccount {
    AgentFolder folder;
    // Outdated also when a part beside them is, or is missing though it could be there.
    AgentHooks::State hooks = AgentHooks::State::Absent;
    QString error;         // why it is Unreadable
    bool hasParts = false; // skills or the mod, with the hooks or without
};

// The agents' usual folders, the ones beside them that they have used, and those that have had our
// hooks.
QList<AgentFolder> findAgentFolders(const AppPaths &paths, const QString &home);

AgentAccount lookAtAgentFolder(const AppPaths &paths, const AgentFolder &folder);

// Whether the user has chosen this folder for us: it is the agent's usual one, or it has our hooks.
// A hook names its session's folder, and no program is run on one that only a hook names.
bool isChosenFolder(const AppPaths &paths, const AgentFolder &folder);

// Our hooks in a folder, to look at or to change.
AgentHooks hooksIn(const AppPaths &paths, const AgentFolder &folder);

// What was done with the hooks and the rest. An error of what comes later leaves what was done.
struct AgentChange {
    bool changed = false; // the hooks, or what the agent needs beside them
    QString error;
    QStringList backups;
    QStringList notes; // a sentence for each part that is not in, while the hooks are
};

// Puts everything in, or right: the hooks, the skills, the mod, and the agent's own setting for
// its list of tasks. What the agent does not take is left out. A file that someone else wrote
// stays, and a note says so. The first start of a new program takes long on macOS, and an agent
// could end the hook before it runs, so this starts it once.
AgentChange setUpAgentFolder(const AppPaths &paths, const AgentFolder &folder);

// Takes the hooks, the mod and the skills out. The agent's own setting stays.
AgentChange clearAgentFolder(const AppPaths &paths, const AgentFolder &folder);

// Whether the user should look at them: nobody has chosen any yet, or those that were chosen have
// hooks of another version, or of a copy that has moved.
bool agentFoldersNeedALook(const AppPaths &paths, const QString &home);

} // namespace highraven
