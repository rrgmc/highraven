#include "support/GuardMark.h"

#include <csignal>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <sys/sysctl.h>
#include <unistd.h>

namespace
{

// The processes of this user, or none when more start than there is room for: the next look gets
// them.
std::vector<kinfo_proc> ownProcesses()
{
    int name[] = {CTL_KERN, KERN_PROC, KERN_PROC_UID, static_cast<int>(::getuid())};
    std::size_t size = 0;
    if (::sysctl(name, 4, nullptr, &size, nullptr, 0) != 0)
        return {};
    std::vector<kinfo_proc> processes(size / sizeof(kinfo_proc) + 64);
    size = processes.size() * sizeof(kinfo_proc);
    if (::sysctl(name, 4, processes.data(), &size, nullptr, 0) != 0)
        return {};
    processes.resize(size / sizeof(kinfo_proc));
    return processes;
}

std::size_t longestArguments()
{
    int name[] = {CTL_KERN, KERN_ARGMAX};
    int longest = 0;
    std::size_t size = sizeof longest;
    return ::sysctl(name, 2, &longest, &size, nullptr, 0) == 0 ? static_cast<std::size_t>(longest)
                                                               : 0;
}

} // namespace

// The system gives a process's arguments and then the environment that it was started with, each
// with a zero behind it.
bool highraven::testing::killMarked(const std::string &variable)
{
    static std::vector<char> memory(longestArguments());
    if (memory.empty())
        return false;
    const std::string wanted = '\0' + variable + '\0';
    bool found = false;
    for (const kinfo_proc &process : ownProcesses()) {
        const pid_t id = process.kp_proc.p_pid;
        int name[] = {CTL_KERN, KERN_PROCARGS2, id};
        std::size_t size = memory.size();
        if (id <= 1 || ::sysctl(name, 3, memory.data(), &size, nullptr, 0) != 0)
            continue;
        if (std::string_view(memory.data(), size).find(wanted) != std::string_view::npos) {
            ::kill(id, SIGKILL);
            found = true;
        }
    }
    return found;
}
