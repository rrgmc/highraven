#pragma once

#include <cstdint>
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
    // Whose event this is, such as "claude". Watcher needs it to read the input.
    std::string agent;
    // For an event whose hook is killed soon (Claude Code's SessionEnd): write the spool file
    // before anything else.
    bool spoolFirst = false;
    // The input is what an agent gives its status line, not an event: of it only the state goes to
    // Watcher, and only when that runs (docs/antigravity.md, "The status line").
    bool statusLine = false;
    // The event says how things are at this moment, so it goes to Watcher only when that runs, and
    // is never spooled.
    bool liveOnly = false;
    // --hand-over-ms: the milliseconds that a test copy gives Watcher, in place of 200. For a test
    // on a machine so busy that a process can wait longer than that for a processor.
    std::int64_t handOverMilliseconds = 0;

    // A --data without a folder must not fall back to the installed copy's files.
    bool usable() const { return !testMode || !dataFolder.empty(); }
    // The time that Watcher has to take an event, in microseconds. An installed copy has 200 ms
    // whatever its command line says (docs/watcher.md, "The hand-over").
    std::int64_t handOverTime() const;

    // `arguments` does not hold the program's name.
    static HookOptions parse(const std::vector<std::string> &arguments);
};

} // namespace highraven
