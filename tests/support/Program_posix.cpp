#include "support/Program.h"

#include <csignal>

namespace highraven
{

void Program::prepare() {}

bool Program::askToStop()
{
    // 0 once it has ended, which would be this whole process group.
    const auto id = static_cast<pid_t>(m_process.processId());
    return id > 0 && ::kill(id, SIGTERM) == 0;
}

bool Program::endAsACrash()
{
    const auto id = static_cast<pid_t>(m_process.processId());
    return id > 0 && ::kill(id, SIGABRT) == 0;
}

bool killProcess(qint64 id)
{
    return id > 1 && ::kill(static_cast<pid_t>(id), SIGKILL) == 0;
}

bool freezeProcess(qint64 id)
{
    return id > 1 && ::kill(static_cast<pid_t>(id), SIGSTOP) == 0;
}

bool resumeProcess(qint64 id)
{
    return id > 1 && ::kill(static_cast<pid_t>(id), SIGCONT) == 0;
}

} // namespace highraven
