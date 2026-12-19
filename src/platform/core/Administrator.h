#pragma once

#include <QString>

namespace highraven
{

// What an administrator's command needs to set something up for the whole computer. Windows only.

// Whether this process has an administrator's rights now. The ordinary terminal of an administrator
// does not give them.
bool isAdministrator();

// From here on this process works on the files of the service whose account has `accountSid`: they
// are private to that account, in place of the user's (platform/core/PrivateFiles.h). New files
// belong to the group of the administrators. If they belonged to the user, every program of the
// user could change who may open them.
bool workForService(const QString &accountSid, QString *error);

// Whether `folder` can hold a service's data: it is not there yet, or nobody but the service and
// administrators can have put anything in it. Every user may make folders in C:\ProgramData, also
// one that waits there for a service to come. Call workForService() first.
bool isSafeForService(const QString &folder, const QString &accountSid, QString *error);

// "C:/Program Files" and "C:/ProgramData". From Windows, and not from the environment, which any
// program of the user can have changed.
QString programFilesFolder();
QString programDataFolder();

} // namespace highraven
