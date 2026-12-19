#include "collector/SocketOptions.h"

#include <winsock2.h>
#include <ws2tcpip.h>

namespace highraven
{

bool setUnacknowledgedLimit(qintptr socket, std::chrono::seconds limit)
{
    const DWORD value = static_cast<DWORD>(limit.count());
    return setsockopt(static_cast<SOCKET>(socket), IPPROTO_TCP, TCP_MAXRT,
                      reinterpret_cast<const char *>(&value), sizeof value) == 0;
}

} // namespace highraven
