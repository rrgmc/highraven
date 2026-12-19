#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace highraven
{

// A running process, as platform/core/ProcessIdentity.h tells one from another.
struct HookProcess {
    std::int64_t id = 0;
    std::string started; // IDs are used again, so this too
    std::string program; // its path, or only a name where the system does not give the path
};

// What runs this hook: its parent first, then the parent's parent, at most `limit` of them. It ends
// where one is gone or cannot be seen, so it is empty when the hook has lost its parent already.
// The hook does not know which of them is the agent: that is Reporter's to say.
std::vector<HookProcess> hookAncestors(std::size_t limit = 8);

// Where these IDs mean something, or empty where that is the whole computer: the same as
// processPlace() of platform/core.
std::string hookProcessPlace();

} // namespace highraven
