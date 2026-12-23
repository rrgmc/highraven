#include "platform/core/SteadyClock.h"

#include <atomic>

namespace highraven
{

namespace
{

constinit std::atomic<SteadyClock::Source> source{nullptr};

} // namespace

SteadyClock::time_point SteadyClock::now()
{
    const Source other = source.load(std::memory_order_acquire);
    return other ? other() : std::chrono::steady_clock::now();
}

void SteadyClock::setSource(Source other)
{
    source.store(other, std::memory_order_release);
}

} // namespace highraven
