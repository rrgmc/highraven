// highraven_test_guard <mark>: waits until its stdin ends, which is when the test that started it
// is gone, and then ends every process with the mark (TestGuard.h). It has no Qt, so that it starts
// at once.
#include "support/GuardMark.h"

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <string>
#include <thread>

#include <unistd.h>

using namespace std::chrono_literals;

namespace
{

// The pauses before each look, until as many in a row have found nothing. One look is not enough: a
// program that the test was just starting lets go of the pipe a moment before it gets its new
// environment, and one that was ended can have started another before that.
constexpr std::chrono::milliseconds kPauses[] = {0ms, 50ms, 100ms, 200ms, 400ms};
// A process that the system cannot end does not keep the guard for good.
constexpr int kMostLooks = 500;

void waitForTheTest()
{
    char ignored;
    ssize_t size;
    do {
        size = ::read(STDIN_FILENO, &ignored, 1);
    } while (size > 0 || (size < 0 && errno == EINTR));
}

} // namespace

int main(int argc, char *argv[])
{
    if (argc != 2)
        return 2;
    const std::string variable = std::string(highraven::testing::kGuardMark) + '=' + argv[1];
    waitForTheTest();
    std::size_t next = 0;
    for (int look = 0; look < kMostLooks && next < std::size(kPauses); ++look) {
        std::this_thread::sleep_for(kPauses[next]);
        next = highraven::testing::killMarked(variable) ? 1 : next + 1;
    }
    return 0;
}
