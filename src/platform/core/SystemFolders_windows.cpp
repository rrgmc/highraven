#include "platform/core/SystemFolders.h"

#include <QDir>

namespace highraven
{

QString homeFolder()
{
    const QString profile = qEnvironmentVariable("USERPROFILE");
    return profile.isEmpty() ? QDir::homePath() : QDir::fromNativeSeparators(profile);
}

} // namespace highraven
