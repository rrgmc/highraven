#pragma once

#include <QString>

#include <windows.h>

#include <memory>

// What Windows' owners and access lists say about a file of ours. Windows only, and apart from
// PrivateFiles_windows.cpp so that a test can ask about an owner that it cannot give to a file.
namespace highraven
{

struct LocalFreer {
    void operator()(void *memory) const { LocalFree(memory); }
};
using LocalMemory = std::unique_ptr<void, LocalFreer>;

// The owner of a file can always change who may open it, whatever its list says.
enum class OwnerIs {
    Ours,    // this user, the account of keepFilesPrivateTo(), SYSTEM or Administrators
    Unknown, // an account of a Windows that is gone, as after a backup was restored
    Another
};

enum class ListIs {
    Private,    // only this user (or that account), SYSTEM and Administrators have access
    Unfinished, // they too, but not as we make it: empty, or a folder's that lets the folder above
                // change it, or that does not hand its rights on to what is made inside
    Unknown,    // besides them only accounts of a Windows that is gone
    Open        // somebody else has access, or it has an entry of a kind that is not known here
};

// `descriptor` has to have an owner.
OwnerIs ownerIs(PSECURITY_DESCRIPTOR descriptor);
bool isOurs(PSID account);
ListIs listIs(PSECURITY_DESCRIPTOR descriptor, bool isFolder);

// Whose files they are, as "S-1-5-…": this user's, unless keepFilesPrivateTo() named another
// account. Empty when Windows does not say, and then nothing is private.
QString filesAccount();

} // namespace highraven
