#pragma once

#include "watcher/AgentFolders.h"
#include "watcher/AgentHooks.h"

#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

class AppPaths;

// The agents' config folders on this computer, one for each account, and what they have of ours:
// the hooks, and the skill where the agent takes it. For the commands and for the dialog, which do
// the same. All of it reads and writes files, and none of it needs an event loop. Every AgentFolder
// given here has to name an agent that is known.

struct AgentAccount {
    AgentFolder folder;
    AgentHooks::State hooks = AgentHooks::State::Absent; // Outdated also when the skill is
    QString error;                                       // why it is Unreadable
    bool hasSkill = false;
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
// Whether what goes beside them (Agent::installBeside) is not as it should be.
bool isBesideOutdated(const AppPaths &paths, const AgentFolder &folder);

// What was done with the hooks, and with what goes beside them. An error of the second leaves the
// hooks as they were changed.
struct HooksChange {
    bool changed = false;
    QString error;
    QStringList backups;
};

// Puts the hooks in, or right. The first start of a new program takes long on macOS, and an agent
// could end the hook before it runs, so this starts it once.
HooksChange installAgentHooks(const AppPaths &paths, const AgentFolder &folder);
// Takes them out.
HooksChange uninstallAgentHooks(const AppPaths &paths, const AgentFolder &folder);

// The hooks, and the skill with them or without. `keepTasks` is for an agent with a setting for
// that, and without a value leaves it as it is. On failure gives false and says why in `error`.
bool setUpAgentFolder(const AppPaths &paths, const AgentFolder &folder, bool withSkill,
                      std::optional<bool> keepTasks, QString *error);

// Puts what is there right, in the folders that have had our hooks, after our programs moved: the
// hooks that name an old path, and the skill. Adds neither where the user has none. Gives what went
// wrong.
QStringList renewAgentFolders(const AppPaths &paths);

// Takes the hooks and the skill out. `changed` says whether there were hooks.
bool clearAgentFolder(const AppPaths &paths, const AgentFolder &folder, QString *error,
                      bool *changed = nullptr);

// Whether the user should look at them: nobody has chosen any yet, or those that were chosen have
// hooks of another version, or of a copy that has moved.
bool agentFoldersNeedALook(const AppPaths &paths, const QString &home);

} // namespace highraven
