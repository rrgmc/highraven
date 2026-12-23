#include "support/TestGuard.h"

#include "support/GuardMark.h"

#include <QUuid>

#include <csignal>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

namespace highraven::testing
{

namespace
{

pid_t guardId = 0;

// No other program may hold an end of the pipe: the guard waits until the last writer has gone.
bool closeAtExec(int file)
{
    return ::fcntl(file, F_SETFD, FD_CLOEXEC) == 0;
}

// Starts the guard with the pipe as its stdin and nothing else of the test's: ctest waits for all
// that hold the test's output. In a session of its own, where no signal to the test's process group
// and no Ctrl+C reaches it. Without the environment, or the guard of a test that started this one
// would end it.
bool startGuard(int pipeEnd, const QByteArray &mark)
{
    posix_spawn_file_actions_t files;
    posix_spawnattr_t attributes;
    if (::posix_spawn_file_actions_init(&files) != 0)
        return false;
    if (::posix_spawnattr_init(&attributes) != 0) {
        ::posix_spawn_file_actions_destroy(&files);
        return false;
    }
    ::posix_spawn_file_actions_adddup2(&files, pipeEnd, STDIN_FILENO);
    for (const int output : {STDOUT_FILENO, STDERR_FILENO})
        ::posix_spawn_file_actions_addopen(&files, output, "/dev/null", O_WRONLY, 0);
    ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSID);

    QByteArray program(HIGHRAVEN_TEST_GUARD);
    QByteArray argument(mark);
    char *arguments[] = {program.data(), argument.data(), nullptr};
    char *environment[] = {nullptr};
    const int failed =
        ::posix_spawn(&guardId, program.constData(), &files, &attributes, arguments, environment);
    ::posix_spawnattr_destroy(&attributes);
    ::posix_spawn_file_actions_destroy(&files);
    return failed == 0;
}

} // namespace

bool guard::start()
{
    int ends[2];
    if (::pipe(ends) != 0)
        return false;
    const QByteArray mark = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
    const bool started = closeAtExec(ends[0]) && closeAtExec(ends[1]) && startGuard(ends[0], mark);
    ::close(ends[0]);
    if (!started) {
        ::close(ends[1]);
        return false;
    }
    // The other end stays open for as long as this process lives.
    return qputenv(kGuardMark, mark);
}

// It is this process's child, so its id is its own until it is waited for.
void guard::release()
{
    ::kill(guardId, SIGKILL);
    ::waitpid(guardId, nullptr, 0);
}

void guardProgram(qint64) {}

} // namespace highraven::testing
