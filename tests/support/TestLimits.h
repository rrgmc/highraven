#pragma once

#include <QDeadlineTimer>
#include <QtGlobal>

#include <chrono>

// How long a test may wait, for the waits of support/Wait.h and for Qt's blocking ones.
//
// A wait for a condition is only as long as the condition takes, so its limit costs nothing when
// the test passes. A short one fails on a busy machine, where a step that takes 50 ms can take
// seconds: every such wait gets at least kWaitFloor. A test that checks how long something takes
// measures it itself, and one that sees that nothing happens waits a fixed time (staysFalse() in
// Wait.h).
//
// No wait runs past the test's deadline, which comes before ctest's limit for the whole test: a
// test that is too slow then fails with what it waited for, where ctest would stop it without a
// word.
namespace highraven::testing
{

// The shortest limit of a wait for a condition, before it is scaled.
inline constexpr std::chrono::seconds kWaitFloor{30};
// Without a limit: as long as the deadline allows.
inline constexpr std::chrono::milliseconds kUntilTheDeadline = std::chrono::milliseconds::max();

// What every limit is multiplied by: HIGHRAVEN_TEST_TIME_SCALE, which CMake sets as it multiplies
// ctest's limits (cmake/HighRavenTargets.cmake), or 1.
double timeScale();
std::chrono::milliseconds scaled(std::chrono::milliseconds time);

// When every wait ends: ctest's limit for the test (HIGHRAVEN_TEST_LIMIT, in seconds) less the time
// to fail and end what the test started, from the start of the process. The programs that the test
// starts do not get the variable.
QDeadlineTimer testDeadline();
bool isPastTheDeadline();

// The limit of a wait for a condition that the test gave `asked`: the floor or `asked`, whichever
// is longer, scaled, and not past the deadline.
std::chrono::milliseconds waitLimit(std::chrono::milliseconds asked = {});
// The same for Qt's blocking waits, such as QProcess::waitForFinished().
int waitLimitMs(std::chrono::milliseconds asked = {});

// Says in the test's output that a wait for `what` ended in vain after `waited`, and whether the
// deadline ended it.
void sayWaitFailed(const char *what, std::chrono::milliseconds waited);

// A program that the test started, ended if the test is still running just before ctest's limit:
// then the test says where it was, ends these and exits, where ctest would stop it and leave them
// running. Program does it for its own; this is for those that are started some other way. A test
// that is itself killed, or that crashes, is for TestGuard.h.
void endWithTheTest(qint64 processId);
// One that has ended, or that the test has ended itself.
void forgetProgram(qint64 processId);

// One per system: a hold on a process that keeps its id from going to another one, where the system
// can, and ends it.
namespace held
{
quintptr hold(qint64 processId);
void end(quintptr process);
void release(quintptr process);
} // namespace held

// One per system: runs the watch for ctest's limit in a thread of its own, which gets no signal
// that is for the test.
void startWatch(void (*watch)());

} // namespace highraven::testing
