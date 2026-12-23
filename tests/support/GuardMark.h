#pragma once

#include <string>

// What the guard of a test and the test have in common on macOS and Linux (TestGuard.h).
namespace highraven::testing
{

// The variable with the test's mark, in the environment of every program to end with the test.
inline constexpr char kGuardMark[] = "HIGHRAVEN_TEST_GUARD";

// One per system: kills each process that was started with `variable`, "NAME=value", in its
// environment. False when there was none.
bool killMarked(const std::string &variable);

} // namespace highraven::testing
