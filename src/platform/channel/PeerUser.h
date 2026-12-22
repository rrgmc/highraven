#pragma once

#include <optional>

#include <sys/types.h>

namespace highraven
{

// The user whose program is at the other end of a connected local socket: for who connected, the
// one that listens. From the system. Not on Windows.
std::optional<uid_t> peerUser(int socket);

} // namespace highraven
