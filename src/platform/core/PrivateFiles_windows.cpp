#include "platform/core/AccessList_windows.h"
#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <windows.h>

#include <aclapi.h>
#include <sddl.h>

#include <array>
#include <cstddef>
#include <type_traits>
#include <vector>

namespace highraven
{

namespace
{

struct HandleCloser {
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<std::remove_pointer_t<HANDLE>, HandleCloser>;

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

// What there is at a path, behind the links that it may have.
struct Found {
    DWORD error = ERROR_SUCCESS; // and then nothing else is known
    QString path;                // as Windows writes it, and where it leads when it is a link
    bool isFolder = false;
    bool isLink = false;
    bool isStrangeLink = false; // another account made the link
    OwnerIs owner = OwnerIs::Another;
    ListIs list = ListIs::Open;

    bool isPrivate() const
    {
        return !error && !isStrangeLink && owner == OwnerIs::Ours && list == ListIs::Private;
    }
    // From a backup or an older Windows.
    bool isRestored() const { return owner == OwnerIs::Unknown || list == ListIs::Unknown; }
    // Nobody who can sign in here has, or had, any access but us.
    bool isOnlyOurs() const
    {
        return !error && !isStrangeLink && owner != OwnerIs::Another && list != ListIs::Open;
    }
};

// By name and not through a handle: that needs more rights than an owner has whom the list leaves
// out. Of a link it is the link's own. Null with the reason in GetLastError().
LocalMemory descriptorOf(const QString &native)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    const DWORD code = GetNamedSecurityInfoW(wide(native), SE_FILE_OBJECT,
                                             OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                                             nullptr, nullptr, nullptr, nullptr, &descriptor);
    SetLastError(code);
    return LocalMemory(code == ERROR_SUCCESS ? descriptor : nullptr);
}

// Not for what only looks like a link to old programs, such as a file that OneDrive keeps.
bool isLink(const QString &native)
{
    WIN32_FIND_DATAW data{};
    const HANDLE found = FindFirstFileW(wide(native), &data);
    if (found == INVALID_HANDLE_VALUE)
        return false;
    FindClose(found);
    return (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
           IsReparseTagNameSurrogate(data.dwReserved0);
}

// Where all the links of a path lead. Empty with the reason in GetLastError().
QString behindLinks(const QString &native)
{
    const HANDLE opened = CreateFileW(wide(native), FILE_READ_ATTRIBUTES,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (opened == INVALID_HANDLE_VALUE)
        return {};
    const Handle file(opened);
    std::vector<wchar_t> target(32 * 1024);
    const DWORD size =
        GetFinalPathNameByHandleW(file.get(), target.data(), static_cast<DWORD>(target.size()), 0);
    return size < target.size() ? QString::fromWCharArray(target.data(), size) : QString();
}

Found look(const QString &path)
{
    Found found;
    const auto fail = [&found] {
        found.error = GetLastError();
        return found;
    };
    found.path = QDir::toNativeSeparators(path);
    DWORD attributes = GetFileAttributesW(wide(found.path));
    if (attributes == INVALID_FILE_ATTRIBUTES)
        return fail();
    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) && isLink(found.path)) {
        // The user may have put the files elsewhere. A link belongs to who made it, so one of
        // another account was put in our way.
        found.isLink = true;
        const LocalMemory link = descriptorOf(found.path);
        if (!link)
            return fail();
        found.isStrangeLink = ownerIs(link.get()) == OwnerIs::Another;
        const QString target = behindLinks(found.path);
        if (target.isEmpty())
            return fail();
        found.path = target;
        attributes = GetFileAttributesW(wide(found.path));
        if (attributes == INVALID_FILE_ATTRIBUTES)
            return fail();
    }
    const LocalMemory descriptor = descriptorOf(found.path);
    if (!descriptor)
        return fail();
    found.isFolder = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    found.owner = ownerIs(descriptor.get());
    found.list = listIs(descriptor.get(), found.isFolder);
    return found;
}

// Full access for the owner, SYSTEM and Administrators, and nothing inherited from above.
LocalMemory privateDescriptor(bool folder)
{
    const QString owner = filesAccount();
    if (owner.isEmpty())
        return nullptr;
    const QString inherit = folder ? QStringLiteral("OICI") : QString();
    const QString text =
        QStringLiteral("D:P(A;%1;FA;;;%2)(A;%1;FA;;;SY)(A;%1;FA;;;BA)").arg(inherit, owner);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(wide(text), SDDL_REVISION_1,
                                                              &descriptor, nullptr))
        return nullptr;
    return LocalMemory(descriptor);
}

DWORD setPrivateList(const Found &found)
{
    const LocalMemory descriptor = privateDescriptor(found.isFolder);
    PACL list = nullptr;
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    if (!descriptor || !GetSecurityDescriptorDacl(descriptor.get(), &present, &list, &defaulted))
        return GetLastError();
    QString path = found.path;
    return SetNamedSecurityInfoW(reinterpret_cast<wchar_t *>(path.data()), SE_FILE_OBJECT,
                                 DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                 nullptr, nullptr, list, nullptr);
}

// Gives it the owner of the files that this process makes: Windows allows no other.
bool takeOver(const Found &found)
{
    HANDLE opened = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &opened))
        return false;
    const Handle token(opened);
    alignas(TOKEN_OWNER) std::array<std::byte, sizeof(TOKEN_OWNER) + SECURITY_MAX_SID_SIZE> buffer;
    DWORD size = 0;
    if (!GetTokenInformation(token.get(), TokenOwner, buffer.data(),
                             static_cast<DWORD>(buffer.size()), &size))
        return false;
    QString path = found.path;
    return SetNamedSecurityInfoW(reinterpret_cast<wchar_t *>(path.data()), SE_FILE_OBJECT,
                                 OWNER_SECURITY_INFORMATION,
                                 reinterpret_cast<TOKEN_OWNER *>(buffer.data())->Owner, nullptr,
                                 nullptr, nullptr) == ERROR_SUCCESS;
}

// Only the user can say whether the files are theirs, and only an administrator can change them.
bool sayWhatToDo(const QString &path, QString *error)
{
    if (!error)
        return false;
    // The highest that is shut, as what is in it is no better.
    QString top = path;
    while (true) {
        const QString parent = QFileInfo(top).absolutePath();
        if (parent == top || look(parent).error != ERROR_ACCESS_DENIED)
            break;
        top = parent;
    }
    *error = QStringLiteral(
                 "%1 belongs to another account, as after a backup was restored or Windows was "
                 "installed again, so it is not used. If it is yours, give these two commands in a "
                 "terminal that runs as administrator, and start again:\n"
                 "icacls \"%1\" /setowner \"*%2\" /T /C\n"
                 "icacls \"%1\" /reset /T /C")
                 .arg(QDir::toNativeSeparators(top), filesAccount());
    return false;
}

bool refuseLink(const QString &path, QString *error)
{
    if (error)
        *error =
            QStringLiteral("%1 is a link that another account made, so it is not used. Look at "
                           "where it leads, then delete it")
                .arg(QDir::toNativeSeparators(path));
    return false;
}

bool repair(const QString &path, const Found &found, QString *error);

// What a restored folder holds was restored with it, and has its own owners and lists. What another
// account of this computer owns or can open stays as it is: who reads it decides.
bool repairInside(const QString &folder, QString *error)
{
    QDirIterator inside(folder,
                        QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    while (inside.hasNext()) {
        const QString path = inside.next();
        const Found found = look(path);
        if (found.error == ERROR_ACCESS_DENIED)
            return sayWhatToDo(path, error);
        if (!found.isLink && found.isOnlyOurs() && found.isRestored() &&
            !repair(path, found, error))
            return false;
    }
    return true;
}

// Sets the owner, where that is one of a Windows that is gone, and the list.
bool repair(const QString &path, const Found &found, QString *error)
{
    const bool isRestoredFolder = found.isFolder && found.isRestored();
    // First what is in it: when that fails, the folder still shows it at the next start.
    if (isRestoredFolder && !repairInside(path, error))
        return false;
    if (found.owner == OwnerIs::Unknown && !takeOver(found))
        return sayWhatToDo(path, error);
    if (const DWORD code = setPrivateList(found); code != ERROR_SUCCESS) {
        return code == ERROR_ACCESS_DENIED && found.isRestored() ? sayWhatToDo(path, error)
                                                                 : failed(path, code, error);
    }
    // Again for what the folder's old list kept from us.
    return !isRestoredFolder || repairInside(path, error);
}

bool repairOrRefuse(const QString &path, const Found &found, QString *error)
{
    if (found.isStrangeLink)
        return refuseLink(path, error);
    return found.owner == OwnerIs::Another ? sayWhatToDo(path, error) : repair(path, found, error);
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
        if (const DWORD code = GetLastError(); code != ERROR_ALREADY_EXISTS) {
            if (code == ERROR_ACCESS_DENIED) {
                const Found above = look(parent);
                if (above.error == ERROR_ACCESS_DENIED ||
                    (!above.error && above.owner == OwnerIs::Unknown))
                    return sayWhatToDo(parent, error);
            }
            return failed(path, code, error);
        }
    }
    const Found found = look(path);
    // Setting a folder's list goes through everything in it, so leave one that is right alone.
    if (found.isPrivate() && found.isFolder)
        return true;
    if (found.error == ERROR_ACCESS_DENIED)
        return sayWhatToDo(path, error);
    if (found.error)
        return failed(path, found.error, error);
    if (!found.isFolder)
        return failed(path, ERROR_DIRECTORY, error);
    return repairOrRefuse(path, found, error);
}

bool makePrivate(const QString &path, QString *error)
{
    const Found found = look(path);
    return found.error ? failed(path, found.error, error) : repairOrRefuse(path, found, error);
}

bool isPrivate(const QString &path)
{
    return look(path).isPrivate();
}

bool claimRestored(const QString &path, QString *error)
{
    const Found found = look(path);
    if (found.error == ERROR_ACCESS_DENIED)
        return sayWhatToDo(path, error);
    return found.isOnlyOurs() && repair(path, found, error);
}

// What is made in our folders inherits their list, so it is never open for a moment.
bool openPrivate(QFile &file, const QString &path, QIODevice::OpenMode mode, QString *error)
{
    file.setFileName(path);
    if (!file.open(mode | QIODevice::ReadWrite)) {
        if (error)
            *error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return false;
    }
    if (isPrivate(path) || makePrivate(path, error))
        return true;
    file.close();
    return false;
}

bool openSecret(QFile &file, const QString &path, QString *error)
{
    file.setFileName(path);
    QString why;
    // First, as one from a backup may not open until it is the user's again.
    if (file.exists() && !isPrivate(path) && !claimRestored(path, &why)) {
        if (why.isEmpty())
            why = QStringLiteral("%1: other users can open it, so it is not used").arg(path);
    } else if (file.open(QIODevice::ReadOnly)) {
        return true;
    } else {
        why = QStringLiteral("%1: %2").arg(path, file.errorString());
    }
    if (error)
        *error = why;
    return false;
}

bool mayHoldSecret(const QString & /*path*/, QString * /*error*/)
{
    return true;
}

} // namespace highraven
