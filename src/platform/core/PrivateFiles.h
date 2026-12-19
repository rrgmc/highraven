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
bool ensurePrivateFolder(const QString &path, QString *error = nullptr);

// Makes an existing file or folder private.
bool makePrivate(const QString &path, QString *error = nullptr);

// Whether nobody but the owner (and on Windows SYSTEM and Administrators) has access. Also false
// when that cannot be read.
bool isPrivate(const QString &path);

// From here on the files are another account's, in place of the user's: a service's, for the
// commands that an administrator gives it. Windows only; call workForService() instead
// (platform/core/Administrator.h).
void keepFilesPrivateTo(const QString &accountSid);

} // namespace highraven
