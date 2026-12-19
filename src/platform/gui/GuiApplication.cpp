#include "platform/gui/GuiApplication.h"

#include "platform/gui/AppPicture.h"
#include "platform/gui/Desktop.h"

#include <highraven/Version.h>

#include <QApplication>
#include <QSettings>

namespace highraven
{

namespace
{

// Also the program's own name, and that of its file in packaging/linux/desktop.
QString desktopFileName(App app)
{
    switch (app) {
    case App::Reporter:
        return QStringLiteral("highraven-reporter-tray");
    case App::Collector:
        return QStringLiteral("highraven-collector-tray");
    case App::Ui:
        break;
    }
    return QStringLiteral("highraven");
}

} // namespace

void setUpGuiApplication(const AppPaths &paths, App app)
{
    // QSettings() needs both names.
    QApplication::setOrganizationName(QStringLiteral("highraven"));
    QApplication::setApplicationName(QStringLiteral("highraven"));
    QApplication::setApplicationDisplayName(paths.titled(QStringLiteral("High Raven")));
    QApplication::setApplicationVersion(QLatin1String(kVersion));
    // Wayland finds a window's icon only through it.
    QGuiApplication::setDesktopFileName(desktopFileName(app));
    if (!desktop::macLook()) // the Dock shows the bundle's, and this one would be larger
        QApplication::setWindowIcon(appIcon(app));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, paths.dataFolder(app));
}

} // namespace highraven
