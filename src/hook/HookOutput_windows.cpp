#include "hook/HookOutput.h"

#include <windows.h>

namespace highraven
{

// The hook is built without a console, so one that a terminal starts has no stdout unless it is
// redirected, and has to borrow the terminal's.
void hookPrintLine(const std::string &asciiText)
{
    const std::string line = asciiText + "\r\n";
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE || GetFileType(out) == FILE_TYPE_UNKNOWN) {
        if (!AttachConsole(ATTACH_PARENT_PROCESS))
            return;
        out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                          FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (out == INVALID_HANDLE_VALUE)
            return;
    }
    DWORD written = 0;
    WriteFile(out, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
}

} // namespace highraven
