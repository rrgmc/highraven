#include "hook/HookSystem.h"

#include <cstdlib>

#include <pwd.h>
#include <unistd.h>

namespace highraven
{

std::filesystem::path hookHomeFolder()
{
    if (const char *home = std::getenv("HOME"); home && *home)
        return home;
    const passwd *user = getpwuid(getuid());
    return user && user->pw_dir ? std::filesystem::path(user->pw_dir) : std::filesystem::path();
}

} // namespace highraven
