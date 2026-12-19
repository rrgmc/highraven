#include "support/Program.h"

#include <csignal>

namespace highraven
{

void Program::prepare() {}

bool Program::askToStop()
{
    return ::kill(static_cast<pid_t>(m_process.processId()), SIGTERM) == 0;
}

} // namespace highraven
