#include "hook/HookAncestors.h"

#include "hook/HookSystem.h"

#include <cstdio>
#include <string_view>

#include <unistd.h>

namespace highraven
{

namespace
{

constexpr std::size_t kSmall = 4096;

// The content of a small file without its line end, or empty.
std::string lineOf(const char *path)
{
    std::string text = hookReadFile(path, kSmall).value_or(std::string());
    while (!text.empty() && text.back() == '\n')
        text.pop_back();
    return text;
}

std::string targetOf(const char *link)
{
    char target[kSmall];
    const ssize_t size = ::readlink(link, target, sizeof target);
    return size > 0 ? std::string(target, static_cast<std::size_t>(size)) : std::string();
}

struct Status {
    std::string name;
    char state = 0;
    long long parent = 0;
    unsigned long long start = 0; // in ticks since the system started
};

// /proc/<id>/stat: "<id> (<name>) <state> <parent> …", where the name can hold anything.
bool readStatus(long long id, Status &status)
{
    char path[64];
    std::snprintf(path, sizeof path, "/proc/%lld/stat", id);
    const std::string text = lineOf(path);
    const std::size_t open = text.find('(');
    const std::size_t close = text.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open)
        return false;
    status.name = text.substr(open + 1, close - open - 1);
    // Fields 3 and 4, and 22.
    return std::sscanf(text.c_str() + close + 1,
                       " %c %lld %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s "
                       "%*s %llu",
                       &status.state, &status.parent, &status.start) == 3;
}

} // namespace

std::vector<HookProcess> hookAncestors(std::size_t limit)
{
    std::vector<HookProcess> found;
    const std::string boot = lineOf("/proc/sys/kernel/random/boot_id");
    long long id = ::getppid(); // 0 for one outside this container
    while (!boot.empty() && id > 0 && found.size() < limit) {
        Status status;
        if (!readStatus(id, status) || status.state == 'Z' || status.state == 'X')
            break;
        char path[64];
        std::snprintf(path, sizeof path, "/proc/%lld/exe", id);
        std::string program = targetOf(path);
        // After an update, while the old one still runs.
        constexpr std::string_view deleted = " (deleted)";
        if (program.ends_with(deleted))
            program.resize(program.size() - deleted.size());
        found.push_back({id, std::to_string(status.start) + '@' + boot,
                         program.empty() ? status.name : program});
        id = status.parent;
    }
    return found;
}

std::string hookProcessPlace()
{
    return lineOf("/etc/machine-id") + ' ' + targetOf("/proc/self/ns/pid");
}

} // namespace highraven
