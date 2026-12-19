#include "hook/HookSystem.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <system_error>

#include <fcntl.h>
#include <pwd.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __APPLE__
#include <libproc.h>
#include <mach-o/dyld.h>
#endif

extern char **environ;

namespace highraven
{

namespace
{

constexpr int kIgnored[] = {SIGTERM, SIGHUP, SIGINT, SIGPIPE};

bool writeAll(int file, std::string_view data)
{
    while (!data.empty()) {
        const ssize_t written = ::write(file, data.data(), data.size());
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            return false;
        data.remove_prefix(static_cast<std::size_t>(written));
    }
    return true;
}

// Reads `file` to its end. Goes on past the limit without keeping what it reads, so that whoever
// writes is not cut off.
std::optional<std::string> readAll(int file, std::size_t limit)
{
    std::string data;
    bool tooLong = false;
    static char buffer[65536];
    for (;;) {
        const ssize_t count = ::read(file, buffer, sizeof buffer);
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0)
            return std::nullopt;
        if (count == 0)
            break;
        tooLong = tooLong || data.size() + static_cast<std::size_t>(count) > limit;
        if (!tooLong)
            data.append(buffer, static_cast<std::size_t>(count));
    }
    if (tooLong)
        return std::nullopt;
    return data;
}

} // namespace

std::filesystem::path hookHomeFolder()
{
    if (const char *home = std::getenv("HOME"); home && *home)
        return home;
    const passwd *user = getpwuid(getuid());
    return user && user->pw_dir ? std::filesystem::path(user->pw_dir) : std::filesystem::path();
}

std::filesystem::path hookProgramFolder()
{
    std::error_code error;
#ifdef __APPLE__
    char name[4096];
    std::uint32_t size = sizeof name;
    if (_NSGetExecutablePath(name, &size) != 0)
        return {};
    const std::filesystem::path program = std::filesystem::canonical(name, error);
#else
    const std::filesystem::path program = std::filesystem::read_symlink("/proc/self/exe", error);
#endif
    return error ? std::filesystem::path() : program.parent_path();
}

std::optional<std::string> hookVariable(const char *name)
{
    const char *value = std::getenv(name);
    if (!value || !*value)
        return std::nullopt;
    return value;
}

void hookIgnoreSignals()
{
    for (const int signal : kIgnored)
        std::signal(signal, SIG_IGN);
}

void hookEndAfter(unsigned seconds)
{
    std::signal(SIGALRM, [](int) { _exit(0); });
    ::alarm(seconds);
}

std::optional<std::string> hookReadInput(std::size_t limit)
{
    return readAll(STDIN_FILENO, limit);
}

std::int64_t hookNow()
{
    timeval now = {};
    gettimeofday(&now, nullptr);
    return static_cast<std::int64_t>(now.tv_sec) * 1000000 + now.tv_usec;
}

std::int64_t hookProcessStart()
{
#ifdef __APPLE__
    proc_bsdinfo info = {};
    if (proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &info, sizeof info) == sizeof info)
        return static_cast<std::int64_t>(info.pbi_start_tvsec) * 1000000 +
               static_cast<std::int64_t>(info.pbi_start_tvusec);
#endif
    return hookNow();
}

bool hookMakePrivateFolder(const std::filesystem::path &path)
{
    std::error_code error;
    if (std::filesystem::is_directory(path, error))
        return true;
    if (const std::filesystem::path parent = path.parent_path();
        parent == path || !hookMakePrivateFolder(parent))
        return false;
    return ::mkdir(path.c_str(), 0700) == 0 || errno == EEXIST;
}

bool hookWriteFile(const std::filesystem::path &path, std::string_view data)
{
    const int file = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (file < 0)
        return false;
    const bool written = writeAll(file, data);
    const bool closed = ::close(file) == 0;
    if (!written || !closed)
        ::unlink(path.c_str());
    return written && closed;
}

std::optional<std::string> hookReadFile(const std::filesystem::path &path, std::size_t limit)
{
    const int file = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0)
        return std::nullopt;
    std::optional<std::string> data = readAll(file, limit);
    ::close(file);
    return data;
}

bool hookLockIsHeld(const std::filesystem::path &file)
{
    const int handle = ::open(file.c_str(), O_RDONLY | O_CLOEXEC);
    if (handle < 0)
        return false;
    // Shared, so that hooks never take each other for Reporter.
    const bool held = ::flock(handle, LOCK_SH | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    ::close(handle); // and the lock with it
    return held;
}

bool hookClaim(const std::filesystem::path &file, std::int64_t now, std::int64_t interval)
{
    const int handle = ::open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (handle < 0)
        return false;
    bool claimed = false;
    if (::flock(handle, LOCK_EX | LOCK_NB) == 0) {
        char text[32] = {};
        const ssize_t size = ::read(handle, text, sizeof text - 1);
        const std::int64_t last = size > 0 ? std::strtoll(text, nullptr, 10) : 0;
        // A time in the future comes from a clock that was set back.
        if (last <= 0 || last > now || now - last >= interval) {
            claimed = ::ftruncate(handle, 0) == 0 && ::lseek(handle, 0, SEEK_SET) == 0 &&
                      writeAll(handle, std::to_string(now));
        }
    }
    ::close(handle); // and the lock with it
    return claimed;
}

bool hookStartDetached(const std::filesystem::path &program,
                       const std::vector<std::filesystem::path> &arguments,
                       const std::filesystem::path &folder)
{
    // All memory is taken before the fork.
    std::vector<char *> argv{const_cast<char *>(program.c_str())};
    for (const std::filesystem::path &argument : arguments)
        argv.push_back(const_cast<char *>(argument.c_str()));
    argv.push_back(nullptr);
    std::vector<char *> variables;
    for (char **variable = environ; *variable; ++variable) {
        const std::string_view text = *variable;
        if (!hookIsSessionVariable(text.substr(0, text.find('='))))
            variables.push_back(*variable);
    }
    variables.push_back(nullptr);

    if (::access(program.c_str(), X_OK) != 0)
        return false;
    const pid_t child = ::fork();
    if (child < 0)
        return false;
    if (child == 0) {
        // A session of its own gets neither the SIGTERM nor the SIGKILL sent to the hook's group.
        ::setsid();
        // Not the session's leader, so that it can never take a terminal.
        if (::fork() != 0)
            ::_exit(0);
        for (const int signal : kIgnored)
            std::signal(signal, SIG_DFL);
        std::signal(SIGALRM, SIG_DFL);
        const int null = ::open("/dev/null", O_RDWR);
        for (int file = 0; file < 3; ++file)
            ::dup2(null, file);
        const long files = std::clamp(::sysconf(_SC_OPEN_MAX), 256L, 4096L);
        for (int file = 3; file < files; ++file)
            ::close(file);
        // Where it starts does not matter: every path it gets is absolute.
        if (::chdir(folder.c_str()) != 0 && ::chdir("/") != 0)
            ::_exit(1);
        ::execve(program.c_str(), argv.data(), variables.data());
        ::_exit(1);
    }
    while (::waitpid(child, nullptr, 0) < 0 && errno == EINTR) {
    }
    return true;
}

} // namespace highraven
