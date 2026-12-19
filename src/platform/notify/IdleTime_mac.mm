#include "platform/notify/IdleTime.h"

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>

namespace highraven
{

// Not CGEventSourceSecondsSinceLastEventType: with no window server in reach it waits for a lock
// that its own thread holds, for ever (macOS 27.3).
std::optional<std::chrono::milliseconds> systemIdleTime()
{
    // Nothing without a desktop, such as over SSH. And while another user has the screen, the input
    // is theirs.
    const NSDictionary *session = CFBridgingRelease(CGSessionCopyCurrentDictionary());
    if (![session[(__bridge NSString *)kCGSessionOnConsoleKey] boolValue])
        return std::nullopt;

    const io_service_t input =
        IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("IOHIDSystem"));
    if (input == IO_OBJECT_NULL)
        return std::nullopt;
    const id idle = CFBridgingRelease(
        IORegistryEntryCreateCFProperty(input, CFSTR("HIDIdleTime"), kCFAllocatorDefault, 0));
    IOObjectRelease(input);
    if (![idle isKindOfClass:NSNumber.class])
        return std::nullopt;
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::nanoseconds([idle longLongValue]));
}

} // namespace highraven
