#include "platform.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <random>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#endif

namespace platform {
std::int64_t nowUs() {
    timeval t{};
    gettimeofday(&t, nullptr);
    return static_cast<std::int64_t>(t.tv_sec) * 1000000 + t.tv_usec;
}

std::int64_t processStartUs() {
#ifdef __APPLE__
    proc_bsdinfo info{};
    if (proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &info, sizeof info) == sizeof info)
        return static_cast<std::int64_t>(info.pbi_start_tvsec) * 1000000 + static_cast<std::int64_t>(info.pbi_start_tvusec);
#endif
    return 0; // not measured
}

void surviveTerm() {
    std::signal(SIGTERM, SIG_IGN);
    std::signal(SIGPIPE, SIG_IGN);
}

std::string readStdin() {
    std::string out;
    char buf[65536];
    for (;;) {
        const ssize_t n = read(0, buf, sizeof buf);
        if (n > 0)
            out.append(buf, static_cast<size_t>(n));
        else if (n == 0 || errno != EINTR)
            return out;
    }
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

bool renameFile(const std::string &from, const std::string &to) { return rename(from.c_str(), to.c_str()) == 0; }

bool startDetached(const std::string &exe, const std::vector<std::string> &args) {
    const pid_t child = fork();
    if (child < 0)
        return false;
    if (child == 0) {
        setsid();
        if (fork() != 0)
            _exit(0);
        std::signal(SIGTERM, SIG_DFL);
        const int null = open("/dev/null", O_RDWR);
        for (int fd = 0; fd < 3; ++fd)
            dup2(null, fd);
        std::vector<char *> argv{const_cast<char *>(exe.c_str())};
        for (const auto &a : args)
            argv.push_back(const_cast<char *>(a.c_str()));
        argv.push_back(nullptr);
        execv(exe.c_str(), argv.data());
        _exit(1);
    }
    waitpid(child, nullptr, 0);
    return true;
}

void socketInit() {}
void closeSocket(Socket s) { close(s); }
void setNonBlocking(Socket s, bool on) {
    const int f = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, on ? f | O_NONBLOCK : f & ~O_NONBLOCK);
}
void failFastOnRefusal(Socket) {}
bool connectPending() { return errno == EINPROGRESS; }
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK; }
} // namespace platform
