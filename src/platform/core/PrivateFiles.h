#pragma once

#include <QString>

namespace highraven
{

// Files that hold prompts, replies or tokens are readable by their owner only: mode 700 or 600, or
// on Windows a protected access list with the user, SYSTEM and Administrators. On Windows what is
// made inside such a folder inherits its list; elsewhere the folder itself keeps others out.

// Makes the folder, and makes it private, also when it was there. The folders above it that are
// missing are made private too, such as the root that all our files hang from; the ones that are
// there keep the access they have. The hook does the same (hook/HookSystem.h). On failure gives
// false and says why in `error`, which may be null.
//
// On Windows a folder can belong to an account that is gone, after a backup was restored or Windows
// was installed again. It is given to the user, with what is in it. When Windows does not allow
// that, or another account of this computer owns it, `error` says what the user can do. The same
// goes for makePrivate().
bool ensurePrivateFolder(const QString &path, QString *error = nullptr);

// Makes an existing file or folder private.
bool makePrivate(const QString &path, QString *error = nullptr);

// Whether nobody but the owner (and on Windows SYSTEM and Administrators) has access. Also false
// when that cannot be read. On Windows the owner counts too, as well as who made a link at the end
// of the path, and a folder has to be as ensurePrivateFolder() makes it.
bool isPrivate(const QString &path);

// For a file that is not private: makes it so when no other account of this computer had access,
// and gives true. So what it holds can be trusted, unlike after makePrivate(). That is one from a
// backup or an older Windows, and there are none elsewhere. `error`, which may be null, is set only
// when there is something that the user can do.
bool claimRestored(const QString &path, QString *error = nullptr);

// From here on the files are another account's, in place of the user's: a service's, for the
// commands that an administrator gives it. Windows only; call workForService() instead
// (platform/core/Administrator.h).
void keepFilesPrivateTo(const QString &accountSid);

} // namespace highraven
