#include "platform/core/WallClock.h"

#include <atomic>

namespace highraven
{

namespace
{

constinit std::atomic<WallClock::Source> source{nullptr};

} // namespace

WallClock::time_point WallClock::now()
{
    const Source other = source.load(std::memory_order_acquire);
    return other ? other() : std::chrono::system_clock::now();
}

void WallClock::setSource(Source other)
{
    source.store(other, std::memory_order_release);
}

} // namespace highraven
