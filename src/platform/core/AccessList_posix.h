#pragma once

namespace highraven
{

// The list of users that a system keeps for a file beside its mode, for PrivateFiles_posix.cpp.

// Whether that list lets somebody in whom the mode keeps out. By its path, or for an open file.
bool accessListOpens(const char *path);
bool accessListOpens(int file);

// Takes such a list away from an open file. False with errno when that fails.
bool closeAccessList(int file);

} // namespace highraven
