#include "hook/HookOutput.h"

#include <cstdio>

namespace highraven
{

void hookPrintLine(const std::string &asciiText)
{
    std::printf("%s\n", asciiText.c_str());
}

} // namespace highraven
