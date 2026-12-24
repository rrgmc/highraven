#include "web/ChromeFolders.h"

#include <QByteArray>
#include <QtEnvironmentVariables>

namespace highraven
{

// Qt looks nowhere else when it is given a place, and nothing can be below /dev/null.
void leaveChromeFoldersAlone()
{
    constexpr const char *kVariable = "QTWEBENGINE_CHROMIUM_FLAGS";
    const QByteArray given = qgetenv(kVariable); // a developer's own
    if (!given.contains("--widevine-path="))
        qputenv(kVariable, (given + " --widevine-path=/dev/null/none").trimmed());
}

} // namespace highraven
