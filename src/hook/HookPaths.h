#pragma once

#include <filesystem>

namespace highraven
{

struct HookOptions;

// The files that the hook shares with Watcher. The same places as AppPaths gives, written a second
// time because the hook has no Qt; tests/hook/tst_hookpaths.cpp checks that the two agree.
//
// The hook needs no port of its own: Watcher writes the one it listens on, and the token, to
// watcherEndpointFile().
class HookPaths
{
public:
    // The --data folder, or .highraven in the home folder.
    explicit HookPaths(const HookOptions &options);

    // Empty when there is neither folder: then the hook has nowhere to put anything.
    const std::filesystem::path &root() const { return m_root; }
    std::filesystem::path spoolFolder() const;
    std::filesystem::path watcherEndpointFile() const;
    std::filesystem::path settingsFile() const;
    std::filesystem::path watcherStartFile() const;
    // The lock that Watcher holds as long as it runs (platform/core/InstanceLock.h).
    std::filesystem::path watcherLockFile() const;

private:
    std::filesystem::path watcherFolder() const;

    std::filesystem::path m_root;
};

} // namespace highraven
