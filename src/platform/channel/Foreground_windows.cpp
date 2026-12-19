#include "platform/channel/Foreground.h"

#include <windows.h>

namespace highraven
{

void allowForeground(qint64 processId)
{
    if (processId > 0)
        AllowSetForegroundWindow(static_cast<DWORD>(processId));
}

} // namespace highraven
