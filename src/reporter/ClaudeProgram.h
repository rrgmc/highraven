#pragma once

#include "platform/core/ChildProcess.h"

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

struct CachedSession;

// Running `claude -p` for a summary (docs/claude-code.md, "Running claude -p for a summary").

// The program: `configured` when that is set, else the one on the PATH, else where the installers
// put it. Empty, with a reason, when there is none.
QString findClaude(const QString &configured, const QProcessEnvironment &environment,
                   QString *error);
// The same for one system: the names to look for, best first, and the usual places.
QStringList claudeNames();
QStringList claudePlaces(const QProcessEnvironment &environment);

// A command that gives `arguments` to the program as they are. On Windows a .cmd runs through
// cmd.exe, which has a quoting of its own; nothing, with a reason, for what cannot be passed to it.
std::optional<ChildCommand> programCommand(const QString &program, const QStringList &arguments,
                                           const QProcessEnvironment &environment, QString *error);

// The call for one summary, with the session's own account.
std::optional<ChildCommand> summaryCommand(const QString &program, const QString &model,
                                           const CachedSession &session,
                                           const QProcessEnvironment &environment, QString *error);
// What it reads: the last prompts and the last reply.
QByteArray summaryInput(const CachedSession &session);
// The summary in its output: the first line with something in it, without local paths.
QString summaryIn(const QByteArray &output);

} // namespace highraven
