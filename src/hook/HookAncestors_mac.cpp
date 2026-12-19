#include "hook/HookAncestors.h"

#include <libproc.h>
#include <sys/proc.h>
#include <unistd.h>

namespace highraven
{

std::vector<HookProcess> hookAncestors(std::size_t limit)
{
    std::vector<HookProcess> found;
    pid_t id = ::getppid();
    while (id > 0 && found.size() < limit) {
        proc_bsdinfo info = {};
        // Gives nothing of another user's, such as launchd.
        if (proc_pidinfo(id, PROC_PIDTBSDINFO, 0, &info, sizeof info) !=
                static_cast<int>(sizeof info) ||
            info.pbi_status == SZOMB)
            break;
        char path[PROC_PIDPATHINFO_MAXSIZE] = {};
        const int size = proc_pidpath(id, path, sizeof path);
        const std::uint64_t start = info.pbi_start_tvsec * 1000000 + info.pbi_start_tvusec;
        found.push_back({id, std::to_string(start),
                         size > 0 ? std::string(path, static_cast<std::size_t>(size))
                                  : std::string(info.pbi_comm)});
        id = static_cast<pid_t>(info.pbi_ppid);
    }
    return found;
}

std::string hookProcessPlace()
{
    return {};
}

} // namespace highraven
