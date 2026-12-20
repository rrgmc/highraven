#pragma once

#include <filesystem>

namespace highraven
{

// reporter/hook.json, {"disabled": true}, which "Pause tracking" writes (reporter/TrackingPause.h).
struct HookSettings {
    bool disabled = false;  // the hook is to do nothing
    bool isReadable = true; // false for a file that is no JSON object

    // Without a file, or with one that cannot be read, the hook works: a damaged file must not end
    // the tracking without a word.
    static HookSettings read(const std::filesystem::path &file);
};

} // namespace highraven
