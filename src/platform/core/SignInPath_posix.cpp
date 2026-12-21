#include "platform/core/SignInPath.h"

namespace highraven
{

// A program started at sign-in elsewhere has a PATH that later installs do not change either, but
// there is no system's own idea of a new sign-in's PATH to read: it comes from the shell's files.
QString withSignInPath(const QString &current)
{
    return current;
}

} // namespace highraven
