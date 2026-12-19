#pragma once

#include <cstdint>
#include <string_view>

namespace highraven
{

// A connection to a port of this computer, in which every step ends at one deadline (hookNow()'s
// clock). After a step fails, only closing is left.
class HookSocket
{
public:
    HookSocket();
    ~HookSocket();
    HookSocket(const HookSocket &) = delete;
    HookSocket &operator=(const HookSocket &) = delete;

    // Fails at once when nothing listens.
    bool connect(std::uint16_t port, std::int64_t deadline);
    bool send(std::string_view data, std::int64_t deadline);
    // Reads what is there, at least one byte, and gives how many. 0 at the end, after an error, and
    // when the time is over.
    std::size_t receive(char *buffer, std::size_t size, std::int64_t deadline);

private:
    bool wait(bool toWrite, std::int64_t deadline);

#ifdef _WIN32
    std::uintptr_t m_socket;
#else
    int m_socket;
#endif
};

} // namespace highraven
