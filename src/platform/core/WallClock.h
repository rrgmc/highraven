#pragma once

#include <chrono>

namespace highraven
{

// std::chrono::system_clock, whose time a test can move itself (tests/support/VirtualTime.h). Code
// that compares wall time beside a QTimer takes it from here: with the system's clock the two would
// tell different times in such a test.
struct WallClock {
    using duration = std::chrono::system_clock::duration;
    using rep = duration::rep;
    using period = duration::period;
    using time_point = std::chrono::system_clock::time_point;
    static constexpr bool is_steady = false;

    static time_point now();

    // For tests alone, before anything asks for the time. Null for the system's.
    using Source = time_point (*)();
    static void setSource(Source source);
};

} // namespace highraven
