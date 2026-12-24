#pragma once

#include "watcher/AgentHooks.h"

#include <QProcessEnvironment>

namespace highraven
{

// Our hooks in Antigravity's hooks.json, in a group of our own (docs/antigravity.md, "Where hooks
// run").
const HooksFormat &antigravityHooks();

// `words` as a command for the shell in which Antigravity runs a hook on this system, and the other
// way. Nothing, with a reason, for words that cannot be passed through it, and for a command that
// is not written as ours are. One file for each system.
std::optional<QString> antigravityCommand(const QStringList &words, QString *error);
QStringList antigravityWords(const QString &command);

// Its command line: the names to look for, best first, and the usual places. One file for each
// system.
QStringList antigravityNames();
QStringList antigravityPlaces(const QProcessEnvironment &environment);

// What there is to say of hooks that are in the file and do not run, or empty: the whole group can
// be turned off in Antigravity.
QString antigravityTrust(const AgentHooks &hooks);

} // namespace highraven
