#include "collector/SocketOptions.h"

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

namespace highraven
{

bool setUnacknowledgedLimit(qintptr socket, std::chrono::seconds limit)
{
    const auto value = static_cast<unsigned int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(limit).count());
    return setsockopt(static_cast<int>(socket), IPPROTO_TCP, TCP_USER_TIMEOUT, &value,
                      sizeof value) == 0;
}

} // namespace highraven
