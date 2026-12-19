#include "platform/core/InstanceLock.h"

#include <QDir>

#include <windows.h>

namespace highraven
{

InstanceLock::Result InstanceLock::takeFile()
{
    const QString native = QDir::toNativeSeparators(m_file);
    // Not inherited by the programs we start, and deletable while open.
    const HANDLE file =
        CreateFileW(reinterpret_cast<const wchar_t *>(native.utf16()), GENERIC_READ | GENERIC_WRITE,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        m_error =
            QStringLiteral("%1: %2").arg(native, qt_error_string(static_cast<int>(GetLastError())));
        return Result::Failed;
    }
    OVERLAPPED where{};
    if (LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &where)) {
        m_handle = reinterpret_cast<qintptr>(file);
        return Result::Taken;
    }
    const DWORD code = GetLastError();
    CloseHandle(file);
    if (code == ERROR_LOCK_VIOLATION || code == ERROR_IO_PENDING)
        return Result::AlreadyRunning;
    m_error = QStringLiteral("%1: %2").arg(native, qt_error_string(static_cast<int>(code)));
    return Result::Failed;
}

void InstanceLock::release()
{
    if (m_handle != -1)
        CloseHandle(reinterpret_cast<HANDLE>(m_handle));
    m_handle = -1;
}

} // namespace highraven
