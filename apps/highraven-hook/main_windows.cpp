#include "hook.h"

#include <windows.h>

namespace
{

std::string toUtf8(const wchar_t *text)
{
    const int length = static_cast<int>(wcslen(text));
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, bytes.data(), size, nullptr, nullptr);
    return bytes;
}

} // namespace

int wmain(int argc, wchar_t *argv[])
{
    std::vector<std::string> arguments;
    for (int i = 1; i < argc; ++i)
        arguments.push_back(toUtf8(argv[i]));
    runHook(arguments);
    return 0; // always: exit code 2 would block the session
}
