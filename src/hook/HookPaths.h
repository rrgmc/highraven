#pragma once

#include <filesystem>

namespace highraven
{

struct HookOptions;

// The files that the hook shares with Reporter. The same places as AppPaths gives, written a second
// time because the hook has no Qt; tests/hook/tst_hookpaths.cpp checks that the two agree.
//
// The hook needs no port of its own: Reporter writes the one it listens on, and the token, to
// reporterEndpointFile().
class HookPaths
{
public:
    // The --data folder, or .highraven in the home folder.
    explicit HookPaths(const HookOptions &options);

    // Empty when there is neither folder: then the hook has nowhere to put anything.
    const std::filesystem::path &root() const { return m_root; }
    std::filesystem::path spoolFolder() const;
    std::filesystem::path reporterEndpointFile() const;
    std::filesystem::path settingsFile() const;
    std::filesystem::path reporterStartFile() const;
    // The lock that Reporter holds as long as it runs (platform/core/InstanceLock.h).
    std::filesystem::path reporterLockFile() const;

private:
    std::filesystem::path m_root;
};

} // namespace highraven
