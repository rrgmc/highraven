#include "support/Program.h"

#include <windows.h>

namespace highraven
{

// A hidden console and a process group of its own, so that Ctrl+Break reaches this program alone,
// also when the test itself has no console.
void Program::prepare()
{
    m_process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;
    });
}

bool Program::askToStop()
{
    const DWORD id = static_cast<DWORD>(m_process.processId());
    FreeConsole();
    const bool asked = AttachConsole(id) && GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, id);
    FreeConsole();
    AttachConsole(ATTACH_PARENT_PROCESS);
    return asked;
}

} // namespace highraven
