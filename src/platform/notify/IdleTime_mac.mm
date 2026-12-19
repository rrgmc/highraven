#include "platform/notify/IdleTime.h"

#include <cmath>

#import <CoreGraphics/CoreGraphics.h>

namespace highraven
{

std::optional<std::chrono::milliseconds> systemIdleTime()
{
    const CFTimeInterval seconds = CGEventSourceSecondsSinceLastEventType(
        kCGEventSourceStateCombinedSessionState, kCGAnyInputEventType);
    // Without a desktop, such as over SSH, there is nothing to ask. A number that no computer runs
    // for is no answer either.
    constexpr CFTimeInterval kLongest = 10.0 * 365 * 24 * 3600;
    if (!std::isfinite(seconds) || seconds < 0 || seconds > kLongest)
        return std::nullopt;
    return std::chrono::milliseconds(static_cast<qint64>(seconds * 1000));
}

} // namespace highraven
