#include "platform/core/Programs.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QStringList>

namespace highraven
{

namespace
{

const QString kInside = QStringLiteral(".app/Contents/MacOS");

// The app that has the program when installed, as cmake/HighRavenPackage_mac.cmake puts them.
QString installedApp(const QString &name)
{
    if (name.startsWith(QLatin1String("highraven-collector")))
        return QStringLiteral("High Raven Collector");
    return name == QLatin1String("highraven") ? QStringLiteral("High Raven")
                                              : QStringLiteral("High Raven Reporter");
}

} // namespace

// Installed, an app has its commands and the hook beside its own program. In the build folder only
// the programs with a window or an icon are in a bundle, and all are in one folder.
QString programFile(const QString &name)
{
    const QString own = QCoreApplication::applicationDirPath();
    QString folder = own;
    if (folder.endsWith(kInside)) {
        folder.chop(kInside.size());
        folder = QFileInfo(folder).path();
    }
    const QStringList places{own + u'/' + name, folder + u'/' + name + kInside + u'/' + name,
                             folder + u'/' + installedApp(name) + kInside + u'/' + name};
    for (const QString &place : places) {
        if (QFileInfo(place).isFile())
            return place;
    }
    return folder + u'/' + name;
}

} // namespace highraven
