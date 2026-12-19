#pragma once

#include "reporter/AgentHooks.h"

#include <QProcessEnvironment>

namespace highraven
{

// Our hooks in Codex's hooks.json (docs/codex.md, "Where hooks run").
const HooksFormat &codexHooks();

// `words` as a command for the shell in which Codex runs a hook on this system, and the other way.
// Nothing, with a reason, for words that cannot be passed through it, and for a command that is
// not written as ours are. One file for each system.
std::optional<QString> codexCommand(const QStringList &words, QString *error);
QStringList codexWords(const QString &command);

// Codex skips a hook until the user has said once that it may run, and says nothing. This asks it,
// within a limit, and gives what there is to say of the hooks: empty when it runs all of them.
// `environment` says where to find the program.
QString codexTrust(const AgentHooks &hooks, const QProcessEnvironment &environment);

// The program's names, best first, and where its installers put it. One file for each system.
QStringList codexNames();
QStringList codexPlaces(const QProcessEnvironment &environment);

} // namespace highraven
