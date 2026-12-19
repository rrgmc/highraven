#include "platform/notify/IdleTime.h"

namespace highraven
{

// Each desktop has a way of its own, and Wayland has none that all of them share.
std::optional<std::chrono::milliseconds> systemIdleTime()
{
    return std::nullopt;
}

} // namespace highraven
