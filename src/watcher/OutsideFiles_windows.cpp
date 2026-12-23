#include "watcher/OutsideFiles.h"

#include <windows.h>

#include <winnetwk.h>

#include <array>

namespace highraven
{

QString serverOfDrive(const QString &path)
{
    if (path.size() < 2 || path[1] != u':')
        return {};
    const std::wstring drive = path.first(2).toStdWString();
    if (GetDriveTypeW((drive + L'\\').c_str()) != DRIVE_REMOTE)
        return {};
    std::array<wchar_t, 1024> name{};
    auto size = DWORD(name.size());
    if (WNetGetConnectionW(drive.c_str(), name.data(), &size) != NO_ERROR)
        return {};
    // \\server\share
    return QString::fromWCharArray(name.data()).section(u'\\', 2, 2).toLower();
}

} // namespace highraven
