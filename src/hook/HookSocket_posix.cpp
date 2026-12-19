#include "hook/HookSocket.h"

#include "hook/HookSystem.h"

#include <algorithm>
#include <cerrno>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace highraven
{

HookSocket::HookSocket() : m_socket(::socket(AF_INET, SOCK_STREAM, 0))
{
    if (m_socket >= 0) {
        ::fcntl(m_socket, F_SETFL, ::fcntl(m_socket, F_GETFL, 0) | O_NONBLOCK);
        ::fcntl(m_socket, F_SETFD, FD_CLOEXEC);
    }
}

HookSocket::~HookSocket()
{
    if (m_socket >= 0)
        ::close(m_socket);
}

bool HookSocket::wait(bool toWrite, std::int64_t deadline)
{
    pollfd entry{m_socket, static_cast<short>(toWrite ? POLLOUT : POLLIN), 0};
    for (;;) {
        const std::int64_t left = deadline - hookNow();
        if (left <= 0)
            return false;
        const int timeout = static_cast<int>(std::min<std::int64_t>((left + 999) / 1000, 60000));
        const int ready = ::poll(&entry, 1, timeout);
        if (ready > 0)
            return true; // also after an error, which the next call then gives
        if (ready < 0 && errno != EINTR)
            return false;
    }
}

bool HookSocket::connect(std::uint16_t port, std::int64_t deadline)
{
    if (m_socket < 0)
        return false;
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(m_socket, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0)
        return true;
    if (errno != EINPROGRESS || !wait(true, deadline))
        return false;
    int error = 0;
    socklen_t size = sizeof error;
    return ::getsockopt(m_socket, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && error == 0;
}

bool HookSocket::send(std::string_view data, std::int64_t deadline)
{
    while (!data.empty()) {
        const ssize_t sent = ::send(m_socket, data.data(), data.size(), 0);
        if (sent > 0)
            data.remove_prefix(static_cast<std::size_t>(sent));
        else if (errno != EINTR &&
                 ((errno != EAGAIN && errno != EWOULDBLOCK) || !wait(true, deadline)))
            return false;
    }
    return true;
}

std::size_t HookSocket::receive(char *buffer, std::size_t size, std::int64_t deadline)
{
    while (wait(false, deadline)) {
        const ssize_t count = ::recv(m_socket, buffer, size, 0);
        if (count >= 0)
            return static_cast<std::size_t>(count);
        if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)
            break;
    }
    return 0;
}

} // namespace highraven
