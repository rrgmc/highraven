#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

#include <windows.h>

#include <aclapi.h>
#include <sddl.h>

#include <array>
#include <cstddef>
#include <memory>

namespace highraven
{

namespace
{

struct LocalFreer {
    void operator()(void *memory) const { LocalFree(memory); }
};
using LocalMemory = std::unique_ptr<void, LocalFreer>;

bool failed(const QString &path, DWORD code, QString *error)
{
    if (error)
        *error = QStringLiteral("%1: %2").arg(path, qt_error_string(static_cast<int>(code)));
    return false;
}

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

// The signed-in user's ID, as "S-1-5-…".
QString userSid()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return {};
    alignas(TOKEN_USER) std::array<std::byte, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE> buffer;
    DWORD size = 0;
    const BOOL ok = GetTokenInformation(token, TokenUser, buffer.data(),
                                        static_cast<DWORD>(buffer.size()), &size);
    CloseHandle(token);
    wchar_t *text = nullptr;
    if (!ok ||
        !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid, &text))
        return {};
    const LocalMemory owned(text);
    return QString::fromWCharArray(text);
}

// Full access for the user, SYSTEM and Administrators, and nothing inherited from above.
LocalMemory privateDescriptor(bool folder)
{
    const QString user = userSid();
    if (user.isEmpty())
        return nullptr;
    const QString inherit = folder ? QStringLiteral("OICI") : QString();
    const QString text =
        QStringLiteral("D:P(A;%1;FA;;;%2)(A;%1;FA;;;SY)(A;%1;FA;;;BA)").arg(inherit, user);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(wide(text), SDDL_REVISION_1,
                                                              &descriptor, nullptr))
        return nullptr;
    return LocalMemory(descriptor);
}

} // namespace

bool ensurePrivateFolder(const QString &path, QString *error)
{
    if (!QFileInfo::exists(path)) {
        const QString parent = QFileInfo(path).absolutePath();
        if (parent != path && !QFileInfo::exists(parent) && !ensurePrivateFolder(parent, error))
            return false;
        const LocalMemory descriptor = privateDescriptor(true);
        if (!descriptor)
            return failed(path, GetLastError(), error);
        // Made private at once, never open for a moment. Another program may make it meanwhile.
        SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor.get(), FALSE};
        if (CreateDirectoryW(wide(QDir::toNativeSeparators(path)), &attributes))
            return true;
        if (const DWORD code = GetLastError(); code != ERROR_ALREADY_EXISTS)
            return failed(path, code, error);
    }
    // Setting a folder's list goes through everything in it, so leave one that is right alone.
    return isPrivate(path) || makePrivate(path, error);
}

bool makePrivate(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (!info.exists())
        return failed(path, ERROR_FILE_NOT_FOUND, error);
    const LocalMemory descriptor = privateDescriptor(info.isDir());
    PACL list = nullptr;
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    if (!descriptor || !GetSecurityDescriptorDacl(descriptor.get(), &present, &list, &defaulted))
        return failed(path, GetLastError(), error);
    QString native = QDir::toNativeSeparators(path);
    const DWORD code =
        SetNamedSecurityInfoW(reinterpret_cast<wchar_t *>(native.data()), SE_FILE_OBJECT,
                              DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, list, nullptr);
    return code == ERROR_SUCCESS || failed(path, code, error);
}

bool isPrivate(const QString &path)
{
    PACL list = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(wide(QDir::toNativeSeparators(path)), SE_FILE_OBJECT,
                              DACL_SECURITY_INFORMATION, nullptr, nullptr, &list, nullptr,
                              &descriptor) != ERROR_SUCCESS)
        return false;
    const LocalMemory owned(descriptor);
    if (!list) // no list at all: everyone may do everything
        return false;
    const QStringList allowed{userSid(), QStringLiteral("S-1-5-18"),
                              QStringLiteral("S-1-5-32-544")};
    for (DWORD i = 0; i < list->AceCount; ++i) {
        void *entry = nullptr;
        if (!GetAce(list, i, &entry))
            return false;
        if (static_cast<ACE_HEADER *>(entry)->AceType != ACCESS_ALLOWED_ACE_TYPE)
            continue;
        wchar_t *text = nullptr;
        if (!ConvertSidToStringSidW(&static_cast<ACCESS_ALLOWED_ACE *>(entry)->SidStart, &text))
            return false;
        const LocalMemory ownedText(text);
        if (!allowed.contains(QString::fromWCharArray(text)))
            return false;
    }
    return true;
}

} // namespace highraven
