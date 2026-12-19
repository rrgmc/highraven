#include "support/Program.h"

#include <windows.h>

namespace highraven
{

namespace
{

// Windows has these for debuggers only, without a declaration.
bool callForProcess(const char *function, qint64 id)
{
    using Call = LONG(NTAPI *)(HANDLE);
    const auto call = reinterpret_cast<Call>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), function)));
    const HANDLE process = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, static_cast<DWORD>(id));
    const bool done = call && process && call(process) >= 0;
    if (process)
        CloseHandle(process);
    return done;
}

} // namespace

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

bool Program::freeze()
{
    return callForProcess("NtSuspendProcess", m_process.processId());
}

bool Program::goOn()
{
    return callForProcess("NtResumeProcess", m_process.processId());
}

bool killProcess(qint64 id)
{
    const HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(id));
    const bool done = process && TerminateProcess(process, 1);
    if (process)
        CloseHandle(process);
    return done;
}

} // namespace highraven
