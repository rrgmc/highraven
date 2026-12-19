#pragma once

#include "reporter/ClaudeHooks.h"

#include <QString>
#include <QStringList>

namespace highraven
{

class AppPaths;

// Claude Code's config folders on this computer, one for each account, and what they have of ours:
// the hooks and the skill. For the commands and for the dialog, which do the same. All of it reads
// and writes files, and none of it needs an event loop.

struct ClaudeFolder {
    QString path;
    ClaudeHooks::State hooks = ClaudeHooks::State::Absent; // Outdated also when the skill is
    QString error;                                         // why it is Unreadable
    QString account;                                       // the label in our hooks, or empty
    bool hasSkill = false;
};

// ~/.claude, the ones beside it that Claude Code has used, and those that have had our hooks.
QStringList findClaudeFolders(const AppPaths &paths, const QString &home);

// Whether Claude Code has used it as one. Not sure: a new one is empty.
bool looksLikeClaudeFolder(const QString &folder);

ClaudeFolder lookAtClaudeFolder(const AppPaths &paths, const QString &folder);

// Puts the hooks in, or right. The first start of a new program takes long on macOS, and an agent
// could end the hook before it runs, so this starts it once.
ClaudeHooks::Result installClaudeHooks(const AppPaths &paths, const QString &folder,
                                       const QString &account);

// The hooks, and the skill with them or without. On failure gives false and says why in `error`.
bool setUpClaudeFolder(const AppPaths &paths, const QString &folder, const QString &account,
                       bool withSkill, QString *error);

// Takes the hooks and the skill out. `changed` says whether there were hooks.
bool clearClaudeFolder(const AppPaths &paths, const QString &folder, QString *error,
                       bool *changed = nullptr);

// Whether the user should look at them: nobody has chosen any yet, or those that were chosen have
// hooks of another version, or of a copy that has moved.
bool claudeFoldersNeedALook(const AppPaths &paths, const QString &home);

} // namespace highraven
