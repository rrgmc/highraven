#pragma once

#include <string>

// What the guard of a test and the test have in common on macOS and Linux (TestGuard.h).
namespace highraven::testing
{

// The variable with the test's mark, in the environment of every program to end with the test. Its
// name starts with no HIGHRAVEN: tests take those variables away from a hook, and the watcher that
// the hook starts would be without the mark.
inline constexpr char kGuardMark[] = "TEST_GUARD_OF_HIGHRAVEN";

// One per system: kills each process that was started with `variable`, "NAME=value", in its
// environment. False when there was none.
bool killMarked(const std::string &variable);

} // namespace highraven::testing
