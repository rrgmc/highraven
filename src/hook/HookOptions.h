#pragma once

#include <string>
#include <vector>

namespace highraven
{

// What the hook reads from its command line, in UTF-8. It says nothing about what it does not know:
// a hook installed for a newer version must not fail in the middle of a session.
struct HookOptions {
    bool version = false;
    // --data was given, with a folder or without one.
    bool testMode = false;
    std::string dataFolder;

    // A --data without a folder must not fall back to the installed copy's files.
    bool usable() const { return !testMode || !dataFolder.empty(); }

    // `arguments` does not hold the program's name.
    static HookOptions parse(const std::vector<std::string> &arguments);
};

} // namespace highraven
