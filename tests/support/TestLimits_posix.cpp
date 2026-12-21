#include "support/TestLimits.h"

#include <csignal>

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
