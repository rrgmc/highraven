#include "watcher/OutsideFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <windows.h>

#include <winnetwk.h>

#include <fcntl.h>
#include <io.h>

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

bool openShared(QFile &file)
{
    if (!QFileInfo(file.fileName()).isFile())
        return false;
    const std::wstring path = QDir::toNativeSeparators(file.fileName()).toStdWString();
    const HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    const int descriptor =
        _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_RDONLY | _O_BINARY);
    if (descriptor == -1) {
        CloseHandle(handle);
        return false;
    }
    if (file.open(descriptor, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle))
        return true;
    _close(descriptor);
    return false;
}

} // namespace highraven
