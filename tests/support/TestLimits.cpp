#include "support/TestLimits.h"

#include "support/TestGuard.h"

#include <QHash>
#include <QMutex>
#include <QTest>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <utility>

namespace highraven::testing
{

namespace
{

using namespace std::chrono_literals;
using std::chrono::milliseconds;

// The limits of a test, read once, as the process starts.
struct Limits {
    double scale = 1;
    // ctest's limit, or zero when none was given: the test then runs as long as it takes.
    std::chrono::seconds limit{0};
    // Before ctest's limit: when the waits end, and when the test ends what it started and exits.
    milliseconds waitsEnd{0};
    milliseconds lastWord{0};
};

const Limits &limits()
{
    static const Limits read = [] {
        Limits limits;
        bool ok = false;
        const double scale = qEnvironmentVariable("HIGHRAVEN_TEST_TIME_SCALE").toDouble(&ok);
        if (ok && scale > 0)
            limits.scale = scale;
        const int seconds = qEnvironmentVariableIntValue("HIGHRAVEN_TEST_LIMIT", &ok);
        if (ok && seconds > 0) {
            limits.limit = std::chrono::seconds(seconds);
            // Time to fail what is left, and to stop what the test started. A quarter of the whole
            // at most, for a short limit.
            const auto scaledBy = [&limits](milliseconds time) {
                return milliseconds(
                    static_cast<qint64>(static_cast<double>(time.count()) * limits.scale));
            };
            const milliseconds quarter = limits.limit / 4;
            limits.waitsEnd = limits.limit - std::min(scaledBy(20s), quarter);
            limits.lastWord = limits.limit - std::min(scaledBy(5s), quarter / 4);
        }
        return limits;
    }();
    return read;
}

std::chrono::steady_clock::time_point processStart()
{
    static const auto start = std::chrono::steady_clock::now();
    return start;
}

// The programs to end with the test, never deleted: the watch may need them as the process exits.
struct Programs {
    QMutex mutex;
    QHash<qint64, quintptr> held;
};

Programs &programs()
{
    static auto *const all = new Programs;
    return *all;
}

// Just before ctest's limit: says where the test was, ends the programs that it started and exits.
[[noreturn]] void runOutOfTime()
{
    const char *function = QTest::currentTestFunction(); // read while the test runs on
    qsizetype count = 0;
    {
        Programs &all = programs();
        const QMutexLocker lock(&all.mutex);
        count = all.held.size();
        for (const quintptr process : std::as_const(all.held))
            held::end(process);
    }
    std::fflush(stdout);
    std::fprintf(
        stderr,
        "\nOut of time%s%s: ctest's limit of %lld s comes next. Ended %lld programs that the "
        "test started.\n",
        function ? " in " : "", function ? function : "",
        static_cast<long long>(limits().limit.count()), static_cast<long long>(count));
    std::fflush(stderr);
    std::_Exit(3);
}

// As the process starts: the time from which the deadline counts, and the watch for ctest's limit.
[[maybe_unused]] const bool kStarted = [] {
    processStart();
    if (limits().limit.count() > 0) {
        // The limit is this process's alone. A child that is a test program too would start a watch
        // of its own, and on Windows a program that exits while a thread is still starting can lose
        // what its stdout has buffered (docs/platforms.md).
        qunsetenv("HIGHRAVEN_TEST_LIMIT");
        startWatch([] {
            std::this_thread::sleep_until(processStart() + limits().lastWord);
            runOutOfTime();
        });
    }
    return true;
}();

} // namespace

double timeScale()
{
    return limits().scale;
}

milliseconds scaled(milliseconds time)
{
    // A long one stays far from overflowing.
    const double result = static_cast<double>(time.count()) * timeScale();
    return milliseconds(static_cast<qint64>(std::min(result, 1e15)));
}

QDeadlineTimer testDeadline()
{
    if (limits().limit.count() == 0)
        return QDeadlineTimer(QDeadlineTimer::Forever);
    const auto left = processStart() + limits().waitsEnd - std::chrono::steady_clock::now();
    return QDeadlineTimer(std::max(left, std::chrono::steady_clock::duration::zero()));
}

bool isPastTheDeadline()
{
    return testDeadline().hasExpired();
}

milliseconds waitLimit(milliseconds asked)
{
    const milliseconds wanted = scaled(std::max(asked, milliseconds(kWaitFloor)));
    const QDeadlineTimer deadline = testDeadline();
    if (deadline.isForever())
        return wanted;
    return std::min(wanted,
                    std::chrono::duration_cast<milliseconds>(deadline.remainingTimeAsDuration()));
}

int waitLimitMs(milliseconds asked)
{
    return static_cast<int>(std::min<qint64>(waitLimit(asked).count(), INT_MAX));
}

void sayWaitFailed(const char *what, milliseconds waited)
{
    if (isPastTheDeadline()) {
        qWarning("Waited %lld ms in vain for %s, until the test's deadline: ctest's limit for the "
                 "whole test (%lld s) comes soon",
                 static_cast<long long>(waited.count()), what,
                 static_cast<long long>(limits().limit.count()));
    } else {
        qWarning("Waited %lld ms in vain for %s", static_cast<long long>(waited.count()), what);
    }
}

void endWithTheTest(qint64 processId)
{
    if (processId <= 0)
        return;
    guardProgram(processId);
    Programs &all = programs();
    const QMutexLocker lock(&all.mutex);
    if (!all.held.contains(processId))
        all.held.insert(processId, held::hold(processId));
}

void forgetProgram(qint64 processId)
{
    Programs &all = programs();
    const QMutexLocker lock(&all.mutex);
    const auto it = all.held.constFind(processId);
    if (it == all.held.cend())
        return;
    held::release(*it);
    all.held.erase(it);
}

} // namespace highraven::testing
