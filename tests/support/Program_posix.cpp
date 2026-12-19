#include "support/Program.h"

#include <csignal>

namespace highraven
{

void Program::prepare() {}

bool Program::askToStop()
{
    return ::kill(static_cast<pid_t>(m_process.processId()), SIGTERM) == 0;
}

bool Program::freeze()
{
    return ::kill(static_cast<pid_t>(m_process.processId()), SIGSTOP) == 0;
}

bool Program::goOn()
{
    return ::kill(static_cast<pid_t>(m_process.processId()), SIGCONT) == 0;
}

bool killProcess(qint64 id)
{
    return id > 1 && ::kill(static_cast<pid_t>(id), SIGKILL) == 0;
}

} // namespace highraven
