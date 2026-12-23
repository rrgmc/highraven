#include "platform/channel/Foreground.h"

#include <windows.h>

namespace highraven
{

void allowForeground(qint64 processId)
{
    // ASFW_ANY, the highest number, would let every process.
    if (processId > 0 && processId < qint64(ASFW_ANY))
        AllowSetForegroundWindow(static_cast<DWORD>(processId));
}

} // namespace highraven
