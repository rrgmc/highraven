#include "support/Program.h"

#include <csignal>

namespace highraven
{

void Program::prepare() {}

bool Program::askToStop()
{
    return ::kill(static_cast<pid_t>(m_process.processId()), SIGTERM) == 0;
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
