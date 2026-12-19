#include "platform/core/StopSignals.h"

#include <QSocketNotifier>

#include <cerrno>
#include <csignal>

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace highraven
{

namespace
{

constexpr int kSignals[] = {SIGTERM, SIGINT, SIGHUP};

// The end that the signal handler writes to. A handler may do little more than that.
volatile std::sig_atomic_t s_writeEnd = -1;

void onSignal(int)
{
    const int code = errno;
    const char byte = 1;
    [[maybe_unused]] const ssize_t written = ::write(s_writeEnd, &byte, 1);
    errno = code;
}

} // namespace

struct StopSignals::Private {
    int ends[2] = {-1, -1};
    std::unique_ptr<QSocketNotifier> notifier;
};

StopSignals::StopSignals(QObject *parent) : QObject(parent), d(std::make_unique<Private>())
{
    Q_ASSERT(s_writeEnd == -1);
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, d->ends) != 0) {
        qWarning("No socket pair: the program will not stop cleanly");
        return;
    }
    for (const int end : d->ends) {
        ::fcntl(end, F_SETFD, FD_CLOEXEC);
        ::fcntl(end, F_SETFL, O_NONBLOCK);
    }
    s_writeEnd = d->ends[1];

    d->notifier = std::make_unique<QSocketNotifier>(d->ends[0], QSocketNotifier::Read);
    connect(d->notifier.get(), &QSocketNotifier::activated, this, [this] {
        char byte = 0;
        if (::read(d->ends[0], &byte, 1) == 1)
            emit stopRequested();
    });

    struct sigaction action = {};
    action.sa_handler = onSignal;
    action.sa_flags = static_cast<int>(SA_RESTART | SA_RESETHAND);
    sigemptyset(&action.sa_mask);
    for (const int signal : kSignals)
        ::sigaction(signal, &action, nullptr);
}

StopSignals::~StopSignals()
{
    for (const int signal : kSignals)
        ::signal(signal, SIG_DFL);
    s_writeEnd = -1;
    d->notifier.reset();
    for (const int end : d->ends) {
        if (end != -1)
            ::close(end);
    }
}

} // namespace highraven
