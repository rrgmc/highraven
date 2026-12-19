#pragma once

#include <string>
#include <vector>

// Everything the hook does, with its arguments in UTF-8 and without the program's name. It never
// fails: whatever goes wrong costs an event, not a turn of the session.
void runHook(const std::vector<std::string> &arguments) noexcept;
