#include "hook/HookSocket.h"

#include "hook/HookSystem.h"

#include <winsock2.h>

#include <mstcpip.h>

#include <algorithm>

namespace highraven
{

HookSocket::HookSocket() : m_socket(INVALID_SOCKET)
{
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        return;
    m_socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_socket == INVALID_SOCKET)
        return;
    u_long on = 1;
    ioctlsocket(m_socket, FIONBIO, &on);
    // Or Windows tries a refused connection again for two seconds.
    TCP_INITIAL_RTO_PARAMETERS parameters = {};
    parameters.Rtt = TCP_INITIAL_RTO_UNSPECIFIED_RTT;
    parameters.MaxSynRetransmissions = TCP_INITIAL_RTO_NO_SYN_RETRANSMISSIONS;
    DWORD size = 0;
    WSAIoctl(m_socket, SIO_TCP_INITIAL_RTO, &parameters, sizeof parameters, nullptr, 0, &size,
             nullptr, nullptr);
}

HookSocket::~HookSocket()
{
    // Without WSACleanup: the process is about to end, and it takes time.
    if (m_socket != INVALID_SOCKET)
        closesocket(m_socket);
}

bool HookSocket::wait(bool toWrite, std::int64_t deadline)
{
    const std::int64_t left = std::min<std::int64_t>(deadline - hookNow(), 60000000);
    if (left <= 0)
        return false;
    fd_set wanted;
    fd_set failed; // where a refused connection shows
    FD_ZERO(&wanted);
    FD_ZERO(&failed);
    FD_SET(m_socket, &wanted);
    FD_SET(m_socket, &failed);
    const timeval timeout{static_cast<long>(left / 1000000), static_cast<long>(left % 1000000)};
    return ::select(0, toWrite ? nullptr : &wanted, toWrite ? &wanted : nullptr, &failed,
                    &timeout) > 0 &&
           FD_ISSET(m_socket, &wanted);
}

bool HookSocket::connect(std::uint16_t port, std::int64_t deadline)
{
    if (m_socket == INVALID_SOCKET)
        return false;
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return ::connect(m_socket, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0 ||
           (WSAGetLastError() == WSAEWOULDBLOCK && wait(true, deadline));
}

bool HookSocket::send(std::string_view data, std::int64_t deadline)
{
    while (!data.empty()) {
        const int part = static_cast<int>(std::min<std::size_t>(data.size(), 1u << 30));
        const int sent = ::send(m_socket, data.data(), part, 0);
        if (sent > 0)
            data.remove_prefix(static_cast<std::size_t>(sent));
        else if (WSAGetLastError() != WSAEWOULDBLOCK || !wait(true, deadline))
            return false;
    }
    return true;
}

std::size_t HookSocket::receive(char *buffer, std::size_t size, std::int64_t deadline)
{
    while (wait(false, deadline)) {
        const int part = static_cast<int>(std::min<std::size_t>(size, 1u << 30));
        const int count = ::recv(m_socket, buffer, part, 0);
        if (count >= 0)
            return static_cast<std::size_t>(count);
        if (WSAGetLastError() != WSAEWOULDBLOCK)
            break;
    }
    return 0;
}

} // namespace highraven
