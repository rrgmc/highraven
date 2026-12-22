#include "platform/core/AccessList_posix.h"

#include <fcntl.h>
#include <sys/acl.h>
#include <sys/stat.h>

namespace highraven
{

// Here the list goes before the mode, and what is made in a folder can inherit it.

namespace
{

// The system puts lists that only deny on folders of its own, which open nothing.
bool lets(acl_t list)
{
    if (!list)
        return false; // it has none, or the disk knows none
    bool found = false;
    acl_entry_t entry = nullptr;
    for (int which = ACL_FIRST_ENTRY; !found && acl_get_entry(list, which, &entry) == 0;
         which = ACL_NEXT_ENTRY) {
        acl_tag_t tag = ACL_UNDEFINED_TAG;
        found = acl_get_tag_type(entry, &tag) != 0 || tag != ACL_EXTENDED_DENY;
    }
    acl_free(list);
    return found;
}

} // namespace

bool accessListOpens(const char *path)
{
    return lets(acl_get_file(path, ACL_TYPE_EXTENDED));
}

bool accessListOpens(int file)
{
    return lets(acl_get_fd_np(file, ACL_TYPE_EXTENDED));
}

bool closeAccessList(int file)
{
    if (!accessListOpens(file))
        return true;
    // As "chmod -N" does it.
    const filesec_t change = filesec_init();
    if (!change)
        return false;
    const bool done = filesec_set_property(change, FILESEC_ACL, _FILESEC_REMOVE_ACL) == 0 &&
                      fchmodx_np(file, change) == 0;
    filesec_free(change);
    return done;
}

} // namespace highraven
