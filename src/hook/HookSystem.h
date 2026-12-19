#pragma once

#include <filesystem>

namespace highraven
{

// The user's home folder, or an empty path. The same as homeFolder() of platform/core.
std::filesystem::path hookHomeFolder();

} // namespace highraven
