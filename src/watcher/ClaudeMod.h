#pragma once

#include "watcher/AgentHooks.h"

#include <QByteArray>
#include <QList>
#include <QString>

namespace highraven
{

// Our mod for Claude Code (docs/watcher.md, "The mod"): a plugin whose module runs inside each
// session and tells, through the hook's program, whether the session works or waits. It also asks
// the session at an interval how far it is, or where it stands, which shows nowhere in the chat. In the desktop app it
// adds a row to a menu, which opens the session in High Raven. Claude Code
// loads it by itself from a folder in the config folder's skills. The user chooses whether it is
// there; without it everything works, and only takes longer to be seen.

// The event that it hands over, which no hook of Claude Code's has.
inline const QString kModState = QStringLiteral("HighRavenState");
inline const QString kModDetails = QStringLiteral("HighRavenDetails");
inline const QString kModProgress = QStringLiteral("HighRavenProgress");
inline const QString kModSummary = QStringLiteral("HighRavenSummary");

struct ClaudeModFile {
    QString path;
    QByteArray text;
};
// What it consists of, the file that makes it a plugin last.
QList<ClaudeModFile> claudeModFiles(const QString &configFolder, const AgentHooks::Setup &setup);

// Unreadable is one of that name that someone else wrote: it stays.
AgentHooks::State claudeModState(const QString &configFolder, const AgentHooks::Setup &setup);
FileChange installClaudeMod(const QString &configFolder, const AgentHooks::Setup &setup);
FileChange uninstallClaudeMod(const QString &configFolder, const AgentHooks::Setup &setup);

} // namespace highraven
