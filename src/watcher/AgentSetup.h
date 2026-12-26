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
    bool hasMod = false;
};

// What goes into a folder beside the hooks. What its agent does not take counts for nothing.
struct AgentParts {
    bool skill = false;
    bool mod = false;
    std::optional<bool> keepsTasks = {}; // the agent's own setting; without a value it stays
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
// Whether what goes beside them (Agent::installBeside), or the mod that is there, is not as it
// should be.
bool isBesideOutdated(const AppPaths &paths, const AgentFolder &folder);

// What was done with the hooks, and with what goes beside them. An error of the second leaves the
// hooks as they were changed.
struct HooksChange {
    bool changed = false;
    QString error;
    QStringList backups;
};

// Puts the hooks in, or right. The first start of a new program takes long on macOS, and an agent
// could end the hook before it runs, so this starts it once. A mod that is there is put right too.
HooksChange installAgentHooks(const AppPaths &paths, const AgentFolder &folder);
// Takes them out, and the mod.
HooksChange uninstallAgentHooks(const AppPaths &paths, const AgentFolder &folder);

// Puts the mod in, or right.
HooksChange installAgentMod(const AppPaths &paths, const AgentFolder &folder);

// The hooks, with these parts and without the others. On failure gives false and says why in
// `error`.
bool setUpAgentFolder(const AppPaths &paths, const AgentFolder &folder, const AgentParts &parts,
                      QString *error);

// Takes the hooks, the mod and the skill out. `changed` says whether there were hooks.
bool clearAgentFolder(const AppPaths &paths, const AgentFolder &folder, QString *error,
                      bool *changed = nullptr);

// Whether the user should look at them: nobody has chosen any yet, or those that were chosen have
// hooks of another version, or of a copy that has moved.
bool agentFoldersNeedALook(const AppPaths &paths, const QString &home);

} // namespace highraven
