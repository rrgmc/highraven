#include "hook.h"

#include "hook/HookOptions.h"
#include "hook/HookOutput.h"

#include <highraven/Version.h>

using namespace highraven;

void runHook(const std::vector<std::string> &arguments) noexcept
{
    try {
        const HookOptions options = HookOptions::parse(arguments);
        if (options.version)
            hookPrintLine(std::string("highraven-hook ") + kVersion);
        // The hand-over to Reporter and the spool come with M3 (docs/milestones.md).
    } catch (...) {
        // Nobody to tell: stdout is the agent's, and the session goes on.
    }
}
