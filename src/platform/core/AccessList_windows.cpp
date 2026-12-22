#include "platform/core/AccessList_windows.h"

#include "platform/core/PrivateFiles.h"

#include <sddl.h>

#include <array>
#include <cstddef>
#include <cstring>

namespace highraven
{

namespace
{

// An account's ID. All zeros is none, and equals no other.
struct Account {
    alignas(SID) std::array<std::byte, SECURITY_MAX_SID_SIZE> bytes{};

    PSID sid() const { return const_cast<std::byte *>(bytes.data()); }
    bool is(PSID other) const { return IsValidSid(sid()) && EqualSid(sid(), other); }
    void set(PSID other) { CopySid(static_cast<DWORD>(bytes.size()), sid(), other); }
};

Account readThisUser()
{
    Account account;
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return account;
    alignas(TOKEN_USER) std::array<std::byte, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE> buffer;
    DWORD size = 0;
    if (GetTokenInformation(token, TokenUser, buffer.data(), static_cast<DWORD>(buffer.size()),
                            &size))
        account.set(reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid);
    CloseHandle(token);
    return account;
}

// Of the process, so it stays the same.
const Account &thisUser()
{
    static const Account account = readThisUser();
    return account;
}

// Set once at most, at the start of a command.
Account &otherAccount()
{
    static Account account;
    return account;
}

const Account &account()
{
    return IsValidSid(otherAccount().sid()) ? otherAccount() : thisUser();
}

bool isTheSystem(PSID sid)
{
    return IsWellKnownSid(sid, WinLocalSystemSid) ||
           IsWellKnownSid(sid, WinBuiltinAdministratorsSid);
}

// Whether it was an account of a Windows that is gone, so that nobody can be it here. Only for the
// kinds that people and services have: those of packaged apps have no name either, and are in use.
bool isGone(PSID sid)
{
    const BYTE authority = GetSidIdentifierAuthority(sid)->Value[5];
    const DWORD kind = *GetSidSubAuthority(sid, 0);
    const bool isAccount = (authority == 5 && (kind == SECURITY_NT_NON_UNIQUE ||
                                               kind == SECURITY_SERVICE_ID_BASE_RID)) ||
                           authority == 12; // Entra ID
    if (!isAccount)
        return false;
    std::array<wchar_t, 256> name;
    std::array<wchar_t, 256> domain;
    auto nameSize = static_cast<DWORD>(name.size());
    auto domainSize = static_cast<DWORD>(domain.size());
    SID_NAME_USE use = SidTypeUnknown;
    // Any other failure, such as a domain that does not answer, says nothing.
    return !LookupAccountSidW(nullptr, sid, name.data(), &nameSize, domain.data(), &domainSize,
                              &use) &&
           GetLastError() == ERROR_NONE_MAPPED;
}

} // namespace

bool isOurs(PSID sid)
{
    return isTheSystem(sid) || thisUser().is(sid) || otherAccount().is(sid);
}

OwnerIs ownerIs(PSECURITY_DESCRIPTOR descriptor)
{
    PSID owner = nullptr;
    BOOL defaulted = FALSE;
    if (!GetSecurityDescriptorOwner(descriptor, &owner, &defaulted) || !owner)
        return OwnerIs::Another;
    if (isOurs(owner))
        return OwnerIs::Ours;
    return isGone(owner) ? OwnerIs::Unknown : OwnerIs::Another;
}

ListIs listIs(PSECURITY_DESCRIPTOR descriptor, bool isFolder)
{
    PACL list = nullptr;
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    if (!GetSecurityDescriptorDacl(descriptor, &present, &list, &defaulted) || !present || !list)
        return ListIs::Open; // no list at all: everyone may do everything
    bool hasEntry = false;
    bool hasUnknown = false;
    bool reaches = false; // the account may do everything with it
    bool handsOn = false; // and with what is made in it
    for (DWORD i = 0; i < list->AceCount; ++i) {
        void *entry = nullptr;
        if (!GetAce(list, i, &entry))
            return ListIs::Open;
        const ACE_HEADER header = *static_cast<ACE_HEADER *>(entry);
        if (header.AceType == ACCESS_DENIED_ACE_TYPE)
            continue; // it only takes away
        // Also those that allow something under a condition, or for a kind of object.
        if (header.AceType != ACCESS_ALLOWED_ACE_TYPE)
            return ListIs::Open;
        const auto allowed = static_cast<ACCESS_ALLOWED_ACE *>(entry);
        const PSID sid = &allowed->SidStart;
        hasEntry = true;
        if (account().is(sid)) {
            constexpr BYTE kToAll = OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE;
            const bool isFull = (allowed->Mask & GENERIC_ALL) != 0 ||
                                (allowed->Mask & FILE_ALL_ACCESS) == FILE_ALL_ACCESS;
            reaches = reaches || (isFull && !(header.AceFlags & INHERIT_ONLY_ACE));
            handsOn = handsOn || (isFull && (header.AceFlags & kToAll) == kToAll &&
                                  !(header.AceFlags & NO_PROPAGATE_INHERIT_ACE));
        } else if (!isTheSystem(sid)) {
            if (!isGone(sid))
                return ListIs::Open;
            hasUnknown = true;
        }
    }
    if (hasUnknown)
        return ListIs::Unknown;
    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    const bool isProtected = GetSecurityDescriptorControl(descriptor, &control, &revision) &&
                             (control & SE_DACL_PROTECTED) != 0;
    // A file has its list from the folder that it was made in.
    const bool isFinished = isFolder ? isProtected && reaches && handsOn : hasEntry;
    return isFinished ? ListIs::Private : ListIs::Unfinished;
}

QString filesAccount()
{
    wchar_t *text = nullptr;
    if (!IsValidSid(account().sid()) || !ConvertSidToStringSidW(account().sid(), &text))
        return {};
    const LocalMemory owned(text);
    return QString::fromWCharArray(text);
}

void keepFilesPrivateTo(const QString &accountSid)
{
    Account other;
    PSID sid = nullptr;
    if (ConvertStringSidToSidW(reinterpret_cast<const wchar_t *>(accountSid.utf16()), &sid)) {
        const LocalMemory owned(sid);
        other.set(sid);
    }
    otherAccount() = other;
}

} // namespace highraven
