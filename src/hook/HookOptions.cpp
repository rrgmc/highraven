#include "hook/HookOptions.h"

#include <algorithm>
#include <cstdlib>

namespace highraven
{

namespace
{

// The whole hand-over, from the connection to the answer.
constexpr std::int64_t kHandOverMilliseconds = 200;
// A test copy's longest, well within the 30 s that a hook lives.
constexpr std::int64_t kLongestHandOverMilliseconds = 10000;

} // namespace

HookOptions HookOptions::parse(const std::vector<std::string> &arguments)
{
    HookOptions options;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto value = [&] {
            return i + 1 < arguments.size() ? arguments[++i] : std::string();
        };
        if (arguments[i] == "--version") {
            options.version = true;
        } else if (arguments[i] == "--data") {
            options.testMode = true;
            options.dataFolder = value();
        } else if (arguments[i] == "--agent") {
            options.agent = value();
        } else if (arguments[i] == "--account") {
            value(); // a label, by an older Watcher: the collector names the accounts now
        } else if (arguments[i] == "--spool-first") {
            options.spoolFirst = true;
        } else if (arguments[i] == "--status-line") {
            options.statusLine = true;
        } else if (arguments[i] == "--hand-over-ms") {
            options.handOverMilliseconds = std::strtoll(value().c_str(), nullptr, 10);
        }
    }
    return options;
}

std::int64_t HookOptions::handOverTime() const
{
    const std::int64_t milliseconds =
        testMode && handOverMilliseconds > 0
            ? std::min(handOverMilliseconds, kLongestHandOverMilliseconds)
            : kHandOverMilliseconds;
    return milliseconds * 1000;
}

} // namespace highraven
