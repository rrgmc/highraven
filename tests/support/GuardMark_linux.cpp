#include "support/GuardMark.h"

#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#include <dirent.h>

// /proc/<id>/environ has the environment that a process was started with, each variable with a zero
// behind it. It can be read for one's own processes only.
bool highraven::testing::killMarked(const std::string &variable)
{
    DIR *const folder = ::opendir("/proc");
    if (!folder)
        return false;
    const std::string wanted = '\0' + variable + '\0';
    bool found = false;
    while (const dirent *entry = ::readdir(folder)) {
        const pid_t id = static_cast<pid_t>(std::atoi(entry->d_name)); // 0 for the other files
        if (id <= 1)
            continue;
        std::ifstream file("/proc/" + std::to_string(id) + "/environ", std::ios::binary);
        const std::string environment{std::istreambuf_iterator<char>(file), {}};
        if (('\0' + environment).find(wanted) != std::string::npos) {
            ::kill(id, SIGKILL);
            found = true;
        }
    }
    ::closedir(folder);
    return found;
}
