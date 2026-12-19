#pragma once

#include <string>

namespace highraven
{

// Writes a line to the terminal or pipe that started the hook. Only for --version: in a session,
// what the hook writes to stdout lands in the agent's context.
void hookPrintLine(const std::string &asciiText);

} // namespace highraven
