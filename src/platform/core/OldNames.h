#pragma once

#include <QString>

#include <memory>

namespace highraven
{

class AppPaths;
class Autostart;

// What versions before 0.6.0 left under the old name of the part that watches the agents,
// "Reporter" (docs/one-app.md, "From before 0.6.0").

// Moves its folders to their new names, once: the pairings, tokens and settings are in them. Every
// program calls it before it reads or makes a file there. Waits a while for an old version that
// still runs. On failure gives false and says why in `error`; then the caller must not go on, or it
// would start again with nothing.
bool moveOldFolders(const AppPaths &paths, QString *error);

// The hooks and the skill name programs by their path, which changed too. True from the move on
// until renewed() was called.
bool needsRenewal(const AppPaths &paths);
void renewed(const AppPaths &paths);

// Its entry at sign-in. Null for a copy that stays off the system.
std::unique_ptr<Autostart> oldSignIn(const AppPaths &paths);

// Puts `now` in the place of `old`, unless the user turned `old` off in the system's settings. The
// old one goes last, so that a failure loses nothing. On failure gives false and says why in
// `error`.
bool moveSignIn(Autostart &old, Autostart &now, QString *error);

} // namespace highraven
