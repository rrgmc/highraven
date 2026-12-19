#pragma once

#include "platform/core/ChildProcess.h"

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// Finding and running an agent's own program.

// The first of `names` on the PATH of `environment`, else the first of `places` that is there.
// Empty when there is none.
QString findProgram(const QStringList &names, const QStringList &places,
                    const QProcessEnvironment &environment);

// A command that gives `arguments` to the program as they are. On Windows a .cmd runs through
// cmd.exe, which has a quoting of its own; nothing, with a reason, for what cannot be passed to it.
std::optional<ChildCommand> programCommand(const QString &program, const QStringList &arguments,
                                           const QProcessEnvironment &environment, QString *error);

} // namespace highraven
