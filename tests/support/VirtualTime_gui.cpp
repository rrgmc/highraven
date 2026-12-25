#include "support/VirtualTime.h"

#include <qpa/qwindowsysteminterface.h>

namespace highraven::testing
{

VirtualTime &VirtualTime::installForGui()
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    return install(&QWindowSystemInterface::sendWindowSystemEvents);
}

} // namespace highraven::testing
