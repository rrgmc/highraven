#include "platform/core/SystemFolders.h"

#include <QFile>

#include <pwd.h>
#include <unistd.h>

namespace highraven
{

QString homeFolder()
{
    const QString home = qEnvironmentVariable("HOME");
    if (!home.isEmpty())
        return home;
    const passwd *user = getpwuid(getuid());
    return user && user->pw_dir ? QFile::decodeName(user->pw_dir) : QString();
}

} // namespace highraven
