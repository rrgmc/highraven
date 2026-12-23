#include "platform/core/AccessList_posix.h"

namespace highraven
{

// Mode 600 or 700 closes the list too: the bits of the group are the most that it can give.
bool accessListOpens(const char * /*path*/)
{
    return false;
}

bool accessListOpens(int /*file*/)
{
    return false;
}

bool closeAccessList(int /*file*/)
{
    return true;
}

} // namespace highraven
