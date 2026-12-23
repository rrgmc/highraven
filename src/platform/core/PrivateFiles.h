#pragma once

#include <QIODevice>
#include <QString>

class QFile;

namespace highraven
{

// Files that hold prompts, replies or tokens are readable by their owner only: mode 700 or 600, or
// on Windows a protected access list with the user, SYSTEM and Administrators. On Windows what is
// made inside such a folder inherits its list; elsewhere the folder itself keeps others out.
//
// All of these follow a link that the user made, such as a data folder on another disk, and refuse
// one of another user of the computer. Only a file with a secret may be no link at all.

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

// Makes an existing file or folder private. Not a database that this process has open: closing any
// handle on a file gives up all the locks of the process on it, except on Windows.
bool makePrivate(const QString &path, QString *error = nullptr);

// Whether nobody but the owner (and on Windows SYSTEM and Administrators) has access. Also false
// when that cannot be read. On Windows the owner counts too, as well as who made a link at the end
// of the path, and a folder has to be as ensurePrivateFolder() makes it.
bool isPrivate(const QString &path);

// For a file that is not private: makes it so when no other account of this computer had access,
// and gives true. So what it holds can be trusted, unlike after makePrivate(). That is one from a
// backup or an older Windows, and on the Mac one that is closed but for a list that it inherited
// from its folder. There are none on Linux. `error`, which may be null, is set only
// when there is something that the user can do.
bool claimRestored(const QString &path, QString *error = nullptr);

// Opens the file at `path` for reading and writing, with Append at its end, and makes it when it is
// missing: private from its first moment on, and an older one before it is used. `file` may know no
// name from then on, as Qt gets it open.
bool openPrivate(QFile &file, const QString &path, QIODevice::OpenMode mode,
                 QString *error = nullptr);

// Opens a file with a key or a token of ours for reading, when nobody else had access to it. What
// was looked at is what is read.
bool openSecret(QFile &file, const QString &path, QString *error = nullptr);

// Whether such a file can be at this path. A link cannot. On Windows a link of the user can, and
// isPrivate() looks at who made it.
bool mayHoldSecret(const QString &path, QString *error = nullptr);

// From here on the files are another account's, in place of the user's: a service's, for the
// commands that an administrator gives it. Windows only; call workForService() instead
// (platform/core/Administrator.h).
void keepFilesPrivateTo(const QString &accountSid);

} // namespace highraven
