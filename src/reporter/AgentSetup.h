#pragma once

#include "reporter/AgentFolders.h"
#include "reporter/AgentHooks.h"

#include <QList>
#include <QString>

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
    QString label;                                       // the account's, in our hooks, or empty
    bool hasSkill = false;
};

// The agents' usual folders, the ones beside them that they have used, and those that have had our
// hooks.
QList<AgentFolder> findAgentFolders(const AppPaths &paths, const QString &home);

AgentAccount lookAtAgentFolder(const AppPaths &paths, const AgentFolder &folder);

// Our hooks in a folder, to look at or to change.
AgentHooks hooksIn(const AppPaths &paths, const AgentFolder &folder, const QString &account = {});

// Puts the hooks in, or right. The first start of a new program takes long on macOS, and an agent
// could end the hook before it runs, so this starts it once.
AgentHooks::Result installAgentHooks(const AppPaths &paths, const AgentFolder &folder,
                                     const QString &account);

// The hooks, and the skill with them or without. On failure gives false and says why in `error`.
bool setUpAgentFolder(const AppPaths &paths, const AgentFolder &folder, const QString &account,
                      bool withSkill, QString *error);

// Takes the hooks and the skill out. `changed` says whether there were hooks.
bool clearAgentFolder(const AppPaths &paths, const AgentFolder &folder, QString *error,
                      bool *changed = nullptr);

// Whether the user should look at them: nobody has chosen any yet, or those that were chosen have
// hooks of another version, or of a copy that has moved.
bool agentFoldersNeedALook(const AppPaths &paths, const QString &home);

} // namespace highraven
