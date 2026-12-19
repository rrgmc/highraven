#include "platform/notify/IdleTime.h"

#include <windows.h>

namespace highraven
{

// Of the session that this program runs in.
std::optional<std::chrono::milliseconds> systemIdleTime()
{
    LASTINPUTINFO input{};
    input.cbSize = sizeof(input);
    if (!GetLastInputInfo(&input))
        return std::nullopt;
    return sinceTick(input.dwTime, GetTickCount());
}

} // namespace highraven
