// What differs between the systems, for the M0 hook probe.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#ifdef _WIN32
using Socket = std::uintptr_t;
#else
using Socket = int;
#endif
constexpr Socket kNoSocket = static_cast<Socket>(-1);

namespace platform {
std::int64_t nowUs();          // wall clock, microseconds since 1970
std::int64_t processStartUs(); // when the system created this process
void surviveTerm();            // ignore SIGTERM, where there is one
std::string readStdin();
std::string randomId();
void makeDirs(const std::string &path);
bool renameFile(const std::string &from, const std::string &to);
// Starts a program that outlives this one and its session.
bool startDetached(const std::string &exe, const std::vector<std::string> &args);

void socketInit();
void closeSocket(Socket s);
void setNonBlocking(Socket s, bool on);
void failFastOnRefusal(Socket s); // Windows retries a refused connection for two seconds
bool connectPending();
bool wouldBlock();
} // namespace platform
