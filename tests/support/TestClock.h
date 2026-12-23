#pragma once

#include "platform/core/SteadyClock.h"

namespace highraven::testing
{

// The time of a test that moves it itself (VirtualTime.h), for the waits of Wait.h. Without one,
// `current` is null and they go by the system's.
class TestClock
{
public:
    static inline TestClock *current = nullptr;

    enum class Passing { AsSet, Always };

    virtual SteadyClock::time_point time() const = 0;
    // Handles what has come, or waits up to 10 ms of the system's time for it. The test's time may
    // pass meanwhile, by 10 ms at most.
    virtual void handleNextEvents(Passing passing) = 0;

protected:
    ~TestClock() = default;
};

} // namespace highraven::testing
