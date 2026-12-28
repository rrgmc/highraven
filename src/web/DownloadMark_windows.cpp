#include "web/DownloadMark.h"

#include <QDir>

#include <windows.h>

#include <string>
#include <string_view>

namespace highraven
{

bool markAsDownload(const QString &path)
{
    // A stream beside the file's content. Zone 3 is the internet.
    const std::wstring name =
        (QDir::toNativeSeparators(path) + QStringLiteral(":Zone.Identifier")).toStdWString();
    const HANDLE stream = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
    if (stream == INVALID_HANDLE_VALUE)
        return false;
    constexpr std::string_view text = "[ZoneTransfer]\r\nZoneId=3\r\n";
    DWORD written = 0;
    const bool isWritten =
        WriteFile(stream, text.data(), DWORD(text.size()), &written, nullptr) != 0;
    CloseHandle(stream);
    return isWritten && written == text.size();
}

} // namespace highraven
