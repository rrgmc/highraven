#include "platform/gui/GuiApplication.h"

#include <highraven/Version.h>

#include <QApplication>
#include <QSettings>

namespace highraven
{

void setUpGuiApplication(const AppPaths &paths, App app)
{
    // QSettings() needs both names.
    QApplication::setOrganizationName(QStringLiteral("highraven"));
    QApplication::setApplicationName(QStringLiteral("highraven"));
    QApplication::setApplicationDisplayName(paths.titled(QStringLiteral("High Raven")));
    QApplication::setApplicationVersion(QLatin1String(kVersion));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, paths.dataFolder(app));
}

} // namespace highraven
