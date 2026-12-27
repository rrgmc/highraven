#include "platform/core/SystemLoad.h"

#include <windows.h>

namespace highraven
{

namespace
{

quint64 valueOf(const FILETIME &time)
{
    return (quint64(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

} // namespace

std::optional<CpuTimes> readCpuTimes()
{
    FILETIME idle = {};
    FILETIME kernel = {}; // with the idle time
    FILETIME user = {};
    if (!::GetSystemTimes(&idle, &kernel, &user))
        return std::nullopt;
    const quint64 total = valueOf(kernel) + valueOf(user);
    if (valueOf(idle) > total)
        return std::nullopt;
    return CpuTimes{total - valueOf(idle), total};
}

std::optional<MemoryUse> readMemoryUse()
{
    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof status;
    if (!::GlobalMemoryStatusEx(&status) || status.ullTotalPhys == 0 ||
        status.ullAvailPhys > status.ullTotalPhys)
        return std::nullopt;
    return MemoryUse{status.ullTotalPhys - status.ullAvailPhys, status.ullTotalPhys};
}

} // namespace highraven
