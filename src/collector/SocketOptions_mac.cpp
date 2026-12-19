#include "collector/SocketOptions.h"

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

namespace highraven
{

bool setUnacknowledgedLimit(qintptr socket, std::chrono::seconds limit)
{
    const int value = static_cast<int>(limit.count());
    return setsockopt(static_cast<int>(socket), IPPROTO_TCP, TCP_RXT_CONNDROPTIME, &value,
                      sizeof value) == 0;
}

} // namespace highraven
