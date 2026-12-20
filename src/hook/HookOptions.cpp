#include "hook/HookOptions.h"

namespace highraven
{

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
            value(); // a label, by an older Reporter: the collector names the accounts now
        } else if (arguments[i] == "--spool-first") {
            options.spoolFirst = true;
        }
    }
    return options;
}

} // namespace highraven
