#include "platform.h"

#include <winsock2.h>
#include <mstcpip.h>
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <random>

namespace {
std::int64_t toUs(const FILETIME &f) {
    const auto t = (static_cast<std::int64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
    return t / 10 - 11644473600000000LL;
}
std::string quoted(const std::string &a) { return "\"" + a + "\""; } // the probe's arguments hold no quotes
} // namespace

namespace platform {
std::int64_t nowUs() {
    FILETIME f;
    GetSystemTimePreciseAsFileTime(&f);
    return toUs(f);
}

std::int64_t processStartUs() {
    FILETIME created, exited, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    return toUs(created);
}

void surviveTerm() {}

std::string readStdin() {
    std::string out;
    char buf[65536];
    DWORD n = 0;
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    while (ReadFile(in, buf, sizeof buf, &n, nullptr) && n > 0)
        out.append(buf, n);
    return out;
}

std::string randomId() {
    std::random_device rd;
    char s[33];
    std::snprintf(s, sizeof s, "%08x%08x%08x%08x", rd(), rd(), rd(), rd());
    return s;
}

void makeDirs(const std::string &path) {
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
}

bool renameFile(const std::string &from, const std::string &to) {
    return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

bool startDetached(const std::string &exe, const std::vector<std::string> &args) {
    std::string line = quoted(exe);
    for (const auto &a : args)
        line += " " + quoted(a);

    // Explorer as the parent: outside the hook's job and its process tree.
    DWORD pid = 0;
    if (const HWND shell = GetShellWindow())
        GetWindowThreadProcessId(shell, &pid);
    HANDLE parent = pid ? OpenProcess(PROCESS_CREATE_PROCESS, FALSE, pid) : nullptr;

    STARTUPINFOEXA si{};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES; // all three left empty
    DWORD flags = DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP;
    std::vector<char> mem;
    if (parent) {
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        mem.resize(size);
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(mem.data());
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size);
        UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS, &parent, sizeof parent,
                                  nullptr, nullptr);
        flags |= EXTENDED_STARTUPINFO_PRESENT;
    }
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessA(exe.c_str(), line.data(), nullptr, nullptr, FALSE, flags, nullptr, nullptr,
                                   &si.StartupInfo, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (parent)
        CloseHandle(parent);
    return ok != 0;
}

void socketInit() {
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
}
void closeSocket(Socket s) { closesocket(s); }
void setNonBlocking(Socket s, bool on) {
    u_long v = on ? 1 : 0;
    ioctlsocket(s, FIONBIO, &v);
}
void failFastOnRefusal(Socket s) {
    TCP_INITIAL_RTO_PARAMETERS p{};
    p.Rtt = TCP_INITIAL_RTO_UNSPECIFIED_RTT;
    p.MaxSynRetransmissions = TCP_INITIAL_RTO_NO_SYN_RETRANSMISSIONS;
    DWORD n = 0;
    WSAIoctl(s, SIO_TCP_INITIAL_RTO, &p, sizeof p, nullptr, 0, &n, nullptr, nullptr);
}
bool connectPending() { return WSAGetLastError() == WSAEWOULDBLOCK; }
bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
} // namespace platform
