#include "support/TestLimits.h"

#include <csignal>
#include <thread>

namespace highraven::testing::held
{

// Only the id: a process that has ended can leave it to another one, which is rare enough here.
quintptr hold(qint64 processId)
{
    return static_cast<quintptr>(processId);
}

void end(quintptr process)
{
    if (process > 1)
        ::kill(static_cast<pid_t>(process), SIGKILL);
}

void release(quintptr) {}

} // namespace highraven::testing::held

// Without SIGCHLD, which the system gives to any thread that takes it: Qt's handler reads what the
// thread that starts a QProcess has just written, and the thread sanitizer calls that a race. A
// thread starts with the mask of the one that makes it.
void highraven::testing::startWatch(void (*watch)())
{
    sigset_t child;
    sigset_t before;
    sigemptyset(&child);
    sigaddset(&child, SIGCHLD);
    pthread_sigmask(SIG_BLOCK, &child, &before);
    std::thread(watch).detach();
    pthread_sigmask(SIG_SETMASK, &before, nullptr);
}
