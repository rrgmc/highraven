#include "hook/HookSystem.h"

#include <cstdio>
#include <random>

namespace highraven
{

std::string hookRandomId()
{
    std::random_device random;
    std::string id;
    for (int i = 0; i < 4; ++i) {
        char part[9];
        std::snprintf(part, sizeof part, "%08x", static_cast<unsigned>(random()));
        id += part;
    }
    return id;
}

// A folder's settings can name an account's key or address, and Reporter would use them for every
// session's summary.
bool hookIsSessionVariable(std::string_view name)
{
    return name.starts_with("CLAUDE") || name.starts_with("ANTHROPIC_") ||
           name.starts_with("CODEX_") || name.starts_with("ANTIGRAVITY_") ||
           name == "HIGHRAVEN_SUMMARY";
}

} // namespace highraven
