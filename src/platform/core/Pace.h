#pragma once

#include <chrono>

namespace highraven
{

// The pause before something is looked at or tried again. A test that runs the real programs, whose
// timers it cannot set, makes these pauses HIGHRAVEN_TEST_PACE times shorter (PACE of
// highraven_add_test). It only counts together with HIGHRAVEN_NO_SYSTEM, which every test sets.
//
// Never for a limit, such as how long an answer may take: on a busy machine a shorter one fails.
std::chrono::milliseconds paced(std::chrono::milliseconds pause);

} // namespace highraven
