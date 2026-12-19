#include "platform/core/Programs.h"

namespace highraven
{

QString trayProgram(App app)
{
    return programFile(app == App::Collector ? QStringLiteral("highraven-collector-tray")
                                             : QStringLiteral("highraven-reporter-tray"));
}

} // namespace highraven
