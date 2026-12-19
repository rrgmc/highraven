#include "platform/notify/IdleTime.h"

namespace highraven
{

namespace
{

// The input can be a little ahead of the clock that it is compared with, which would look like
// 49.7 days.
constexpr quint32 kAhead = 1000;

} // namespace

std::chrono::milliseconds sinceTick(quint32 last, quint32 now)
{
    const quint32 since = now - last; // also right when the clock has started again
    return std::chrono::milliseconds(since > ~quint32(0) - kAhead ? 0 : since);
}

} // namespace highraven
