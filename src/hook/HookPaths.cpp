#include "hook/HookPaths.h"

#include "hook/HookOptions.h"
#include "hook/HookSystem.h"

#include <system_error>

namespace highraven
{

namespace
{

std::filesystem::path fromUtf8(const std::string &text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

// Absolute and without "." or ".." parts, as QDir::cleanPath makes it.
std::filesystem::path cleaned(const std::filesystem::path &path)
{
    std::error_code error;
    std::filesystem::path absolute = std::filesystem::absolute(path, error).lexically_normal();
    if (error)
        return {};
    if (!absolute.has_filename() && absolute.has_relative_path())
        absolute = absolute.parent_path(); // "folder/"
    return absolute;
}

} // namespace

HookPaths::HookPaths(const HookOptions &options)
{
    if (options.testMode) {
        if (options.usable())
            m_root = cleaned(fromUtf8(options.dataFolder));
    } else if (const std::filesystem::path home = hookHomeFolder(); !home.empty()) {
        m_root = cleaned(home) / ".highraven";
    }
}

std::filesystem::path HookPaths::spoolFolder() const
{
    return m_root / "spool";
}

// Until a program of this version has moved the folder of before 0.6.0 (platform/core/OldNames.h),
// that one says whether tracking is paused.
std::filesystem::path HookPaths::watcherFolder() const
{
    const std::filesystem::path folder = m_root / "watcher";
    const std::filesystem::path old = m_root / "reporter";
    std::error_code error;
    return !std::filesystem::exists(folder, error) && std::filesystem::exists(old, error) ? old
                                                                                          : folder;
}

std::filesystem::path HookPaths::watcherEndpointFile() const
{
    return watcherFolder() / "endpoint.json";
}

std::filesystem::path HookPaths::settingsFile() const
{
    return watcherFolder() / "hook.json";
}

std::filesystem::path HookPaths::watcherStartFile() const
{
    return watcherFolder() / "start.json";
}

std::filesystem::path HookPaths::watcherLockFile() const
{
    return watcherFolder() / "instance.lock";
}

} // namespace highraven
