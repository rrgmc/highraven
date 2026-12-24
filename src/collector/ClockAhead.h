#pragma once

#include <chrono>

namespace highraven
{

// How far the time of what a machine sends may be ahead of the clock here. Further, its machine's
// clock is wrong, and the time of its arrival counts.
constexpr auto kClockAhead = std::chrono::minutes(10);

} // namespace highraven
