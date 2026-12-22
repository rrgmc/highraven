#pragma once

#include "platform/core/ProcessIdentity.h"

#include <QString>

#include <functional>
#include <optional>

namespace highraven
{

struct HandOver;

// Which process runs the session that a hook came from, as its end is also the session's
// (docs/watcher.md, "When the process ends").
struct SessionProcess {
    enum class Kind {
        NotSaid, // by an older hook, or one that had lost the processes above it: what was known
                 // before still counts
        None,    // none whose end says anything of the session
        Known
    };
    Kind kind = Kind::NotSaid;
    ProcessIdentity process = {}; // with Known
    // With Known: it seems to run in a terminal's window, by the programs above it. So far only
    // Windows' own terminals are known. Which window it is, platform/terminal/Terminal.h finds.
    bool inTerminal = false;
};

// The last part of a program's path in small letters, without ".exe".
QString programName(const QString &path);

// The nearest process above the hook that is an agent's program, by its path. Only shells may be
// between the two: anything else would be another program that runs hooks, maybe inside a session
// that is not this one. `isOwn`, when given, gets the paths of the agent's program and of its
// parent, which is empty when that is gone or is the system itself, and says whether the process
// ends with its session.
SessionProcess
agentProcess(const HandOver &handOver, const std::function<bool(const QString &path)> &isAgent,
             const std::function<bool(const QString &path, const QString &parent)> &isOwn = {});

} // namespace highraven
