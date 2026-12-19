#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/Autostart.h"

#include <QJsonObject>
#include <QStringList>

namespace highraven
{

// "autostart on|off|status", the same for Reporter and the collector.
//
// The running program does it when there is one, asked through its channel: a session of an agent's
// desktop app sees a registry of its own on Windows (docs/platforms.md), where an entry would help
// nobody. `autostart` does it when none runs; null for a copy that stays off the logon entries.

// The command. `arguments` starts with "autostart". Gives the exit code.
int runAutostartCommand(const QString &program, const AppPaths &paths, App app,
                        const QStringList &arguments, Autostart *autostart);

// What the running program answers to {"do": "autostart", "set": "on"}, where "set" may be "off",
// or missing to only look.
QJsonObject answerAutostart(const QJsonObject &request, Autostart *autostart);

} // namespace highraven
