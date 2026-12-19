#include "hook/HookAncestors.h"

#include <windows.h>

#include <winternl.h>

namespace highraven
{

namespace
{

// PROCESS_BASIC_INFORMATION, whose last field has no name in the SDK's header.
struct BasicInformation {
    LONG_PTR exitStatus;
    void *environment;
    ULONG_PTR affinity;
    LONG_PTR priority;
    ULONG_PTR id;
    ULONG_PTR parent;
};

// The ID of the process that started `process`, or 0. It may be gone, and its ID another's.
DWORD parentOf(HANDLE process)
{
    BasicInformation basic = {};
    if (NtQueryInformationProcess(process, ProcessBasicInformation, &basic, sizeof basic, nullptr) <
        0)
        return 0;
    return static_cast<DWORD>(basic.parent);
}

// When it was made, or 0 once it has ended: something can still have it open then.
std::uint64_t startOf(HANDLE process)
{
    FILETIME created, ended, kernel, user;
    DWORD code = 0;
    if (!GetExitCodeProcess(process, &code) || code != STILL_ACTIVE ||
        !GetProcessTimes(process, &created, &ended, &kernel, &user))
        return 0;
    return (static_cast<std::uint64_t>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
}

std::string programOf(HANDLE process)
{
    wchar_t name[2048];
    DWORD size = sizeof name / sizeof *name;
    if (!QueryFullProcessImageNameW(process, 0, name, &size))
        return {};
    const int length = static_cast<int>(size);
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, name, length, nullptr, 0, nullptr, nullptr);
    std::string text(static_cast<std::size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, name, length, text.data(), bytes, nullptr, nullptr);
    return text;
}

} // namespace

// Each process names its parent, so nothing has to list them all, which takes milliseconds.
std::vector<HookProcess> hookAncestors(std::size_t limit)
{
    std::vector<HookProcess> found;
    DWORD id = parentOf(GetCurrentProcess());
    std::uint64_t childStart = startOf(GetCurrentProcess());
    while (id != 0 && found.size() < limit) {
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
        if (!process)
            break;
        const std::uint64_t start = startOf(process);
        // One that is younger than its child has only got the ID of the parent.
        const bool isParent = start != 0 && start <= childStart;
        if (isParent)
            found.push_back({id, std::to_string(start), programOf(process)});
        id = isParent ? parentOf(process) : 0;
        childStart = start;
        CloseHandle(process);
    }
    return found;
}

std::string hookProcessPlace()
{
    return {};
}

} // namespace highraven
