#include "hook/HookOptions.h"

namespace highraven
{

HookOptions HookOptions::parse(const std::vector<std::string> &arguments)
{
    HookOptions options;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        if (arguments[i] == "--version") {
            options.version = true;
        } else if (arguments[i] == "--data") {
            options.testMode = true;
            options.dataFolder = i + 1 < arguments.size() ? arguments[++i] : std::string();
        }
    }
    return options;
}

} // namespace highraven
