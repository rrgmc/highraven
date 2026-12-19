#include "hook/HookSystem.h"

#include <cstdlib>

namespace highraven
{

std::filesystem::path hookHomeFolder()
{
    const wchar_t *profile = _wgetenv(L"USERPROFILE");
    return profile ? std::filesystem::path(profile) : std::filesystem::path();
}

} // namespace highraven
