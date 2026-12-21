#include "platform/core/Programs.h"

namespace highraven
{

QString trayProgram()
{
    return programFile(QStringLiteral("highraven-reporter-tray"));
}

} // namespace highraven
