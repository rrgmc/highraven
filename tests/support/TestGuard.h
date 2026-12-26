#pragma once

#include <QtGlobal>

// Ends the programs that a test started when the test ends without its destructors: by a signal, a
// crash, TerminateProcess() or the time limit of TestLimits.h. Some of our programs are made to
// outlive the one that starts them, so nothing else would end them.
//
// It reaches every program started after guardPrograms(), and those that these start in turn. No
// id has to be known, so the moment at which the test ends does not matter.
// - On macOS and Linux a process of its own, highraven_test_guard, waits for the end of a pipe that
//   only the test holds. It then ends every process with this test's mark, a variable in the
//   environment that each program passes on.
// - On Windows the test joins a job that ends its processes when the test's last handle goes.
//
// A test that ends as it should ends what it started by itself, and the guard does nothing.
namespace highraven::testing
{

// Before the test starts a program, and before it copies its environment for one. Program and
// TestStarter do it; a test that starts one in another way, as with ChildProcess, calls it. More
// than once does no harm.
void guardPrograms();

// One that somebody else started for the test, by its id. Only Windows needs it: a program that
// our own code starts detached is the desktop's child there, and not in the test's job.
void guardProgram(qint64 processId);

// One per system.
namespace guard
{
bool start();
// The test ends as it should: from now on, what still runs stays.
void release();
} // namespace guard

} // namespace highraven::testing
