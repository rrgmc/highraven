#include "platform/core/Administrator.h"

#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QStringList>

#include <windows.h>

#include <aclapi.h>
#include <sddl.h>
#include <shlobj.h>

#include <array>
#include <cstddef>
#include <memory>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

struct LocalFreer {
    void operator()(void *memory) const { LocalFree(memory); }
};
using LocalMemory = std::unique_ptr<void, LocalFreer>;

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

QString describe(DWORD code)
{
    return qt_error_string(static_cast<int>(code)).trimmed();
}

QString knownFolder(const KNOWNFOLDERID &id)
{
    wchar_t *path = nullptr;
    const HRESULT result = SHGetKnownFolderPath(id, 0, nullptr, &path);
    const QString folder = SUCCEEDED(result) ? QString::fromWCharArray(path) : QString();
    CoTaskMemFree(path);
    return QDir::fromNativeSeparators(folder);
}

// Empty when it cannot be read.
QString ownerOf(const QString &native)
{
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(wide(native), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner,
                              nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS)
        return {};
    const LocalMemory owned(descriptor);
    wchar_t *text = nullptr;
    if (!ConvertSidToStringSidW(owner, &text))
        return {};
    const LocalMemory ownedText(text);
    return QString::fromWCharArray(text);
}

} // namespace

bool isAdministrator()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size);
    CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
}

bool workForService(const QString &accountSid, QString *error)
{
    alignas(SID) std::array<std::byte, SECURITY_MAX_SID_SIZE> administrators;
    DWORD size = static_cast<DWORD>(administrators.size());
    TOKEN_OWNER owner{administrators.data()};
    HANDLE token = nullptr;
    const bool ok =
        CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, administrators.data(), &size) &&
        OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_DEFAULT, &token) &&
        SetTokenInformation(token, TokenOwner, &owner, sizeof owner);
    if (!ok)
        *error = describe(GetLastError());
    if (token)
        CloseHandle(token);
    if (ok)
        keepFilesPrivateTo(accountSid);
    return ok;
}

bool isSafeForService(const QString &folder, const QString &accountSid, QString *error)
{
    const QString native = QDir::toNativeSeparators(folder);
    const DWORD attributes = GetFileAttributesW(wide(native));
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND)
            return true;
        *error = u"%1: %2"_s.arg(native, describe(code));
        return false;
    }
    const bool isFolder = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
                          (attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0; // and no link to one
    const QStringList trusted{u"S-1-5-18"_s /* SYSTEM */, u"S-1-5-32-544"_s /* Administrators */,
                              accountSid};
    if (isFolder && trusted.contains(ownerOf(native)) && isPrivate(folder))
        return true;
    *error = u"%1 is there already, and others than the service can have put something in it. Look "
             "at what it is, then move or delete it"_s.arg(native);
    return false;
}

QString programFilesFolder()
{
    return knownFolder(FOLDERID_ProgramFiles);
}

QString programDataFolder()
{
    return knownFolder(FOLDERID_ProgramData);
}

} // namespace highraven
