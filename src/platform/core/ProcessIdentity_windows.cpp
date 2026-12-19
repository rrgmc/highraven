#include "platform/core/ProcessIdentity.h"

#include <windows.h>

namespace highraven
{

QString processPlace()
{
    return {};
}

ProcessLook lookAtProcess(qint64 id)
{
    const HANDLE process =
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(id));
    if (!process) {
        // Any other error, such as no access, comes from one that is there.
        return {GetLastError() == ERROR_INVALID_PARAMETER ? ProcessState::Gone
                                                          : ProcessState::Unknown};
    }
    ProcessLook look;
    FILETIME created, ended, kernel, user;
    DWORD code = 0;
    if (GetExitCodeProcess(process, &code) && code != STILL_ACTIVE) {
        look.state = ProcessState::Gone; // and something still has it open
    } else if (GetProcessTimes(process, &created, &ended, &kernel, &user)) {
        look.state = ProcessState::Running;
        look.started = QString::number((static_cast<quint64>(created.dwHighDateTime) << 32) |
                                       created.dwLowDateTime);
    }
    CloseHandle(process);
    return look;
}

} // namespace highraven
