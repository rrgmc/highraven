// Measures the hand-over with the real hook and Reporter's receiving side: how long an event takes
// from the start of the hook's process to its arrival, and how long the process lives.
//
//     hook_bench [hooks for each line, 200 by default]
#include "handover/HookCopy.h"
#include "hook/HookAncestors.h"
#include "platform/core/InstanceLock.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>

#include <algorithm>
#include <cstdio>

using namespace highraven;

namespace
{

void print(const char *what, QList<qint64> times)
{
    std::sort(times.begin(), times.end());
    const auto at = [&](double part) {
        return static_cast<long long>(times[std::min<qsizetype>(
            times.size() - 1, static_cast<qsizetype>(part * double(times.size())))]);
    };
    std::printf("  %-10s p50 %4lld  p90 %4lld  p99 %4lld  max %4lld ms\n", what, at(0.5), at(0.9),
                at(0.99), static_cast<long long>(times.last()));
}

// Waits in a real event loop, as Reporter does, until something quits it. False, with a line that
// says so, when nothing does for longer than the 30 s between two looks at the spool.
bool wait(QEventLoop &loop, const char *what)
{
    QTimer::singleShot(40000, &loop, [&] { loop.exit(1); });
    if (loop.exec() == 0)
        return true;
    std::fprintf(stderr, "%s: nothing came for 40 s\n", what);
    return false;
}

// Runs `count` hooks, `together` at a time.
bool measure(const char *title, int count, int together, qsizetype size, bool listening)
{
    const HookCopy copy;
    RecordingSink sink;
    // The hook sends only while Reporter's lock is held.
    InstanceLock lock(copy.paths(), App::Reporter);
    if (listening && lock.take() != InstanceLock::Result::Taken)
        return false;
    Intake intake(copy.paths(), sink, {});
    sink.intake = &intake;
    QString error;
    if (listening && !intake.start(&error))
        return false;

    QList<qint64> lives;
    for (int number = 0; number < count; number += together) {
        std::vector<std::unique_ptr<QProcess>> hooks;
        QEventLoop loop;
        int running = together;
        QElapsedTimer time;
        time.start();
        for (int i = 0; i < together; ++i) {
            auto hook = std::make_unique<QProcess>();
            QObject::connect(hook.get(), &QProcess::finished, hook.get(), [&] {
                lives.append(time.elapsed());
                if (--running == 0)
                    loop.quit();
            });
            QObject::connect(hook.get(), &QProcess::errorOccurred, hook.get(), [&hook = *hook] {
                std::fprintf(stderr, "a hook: %s\n", qPrintable(hook.errorString()));
            });
            hook->start(copy.hook(), copy.arguments());
            hook->write(hookInput(number + i, size));
            hook->closeWriteChannel();
            hooks.push_back(std::move(hook));
        }
        if (!wait(loop, "the hooks' end"))
            return false;
    }

    std::printf("%s\n", title);
    if (listening) {
        QEventLoop loop;
        QTimer look;
        QObject::connect(&look, &QTimer::timeout, &loop, [&] {
            if (sink.events.size() >= lives.size())
                loop.quit();
        });
        look.start(5);
        if (!wait(loop, "the events"))
            return false;
        QList<qint64> arrivals;
        qsizetype spooled = 0;
        for (const HandOver &event : std::as_const(sink.events)) {
            arrivals.append(event.at.msecsTo(event.arrived));
            spooled += event.spooled ? 1 : 0;
        }
        print("arrival", arrivals);
        std::printf("  %lld of %lld came through the spool\n", static_cast<long long>(spooled),
                    static_cast<long long>(sink.events.size()));
    }
    print("life", lives);
    std::fflush(stdout);
    return true;
}

// What of a hook's life goes into looking at the processes above it.
void measureAncestors()
{
    QList<qint64> times;
    std::size_t found = 0;
    for (int i = 0; i < 1000; ++i) {
        QElapsedTimer time;
        time.start();
        hookProcessPlace();
        found = hookAncestors().size();
        times.append(time.nsecsElapsed() / 1000);
    }
    std::sort(times.begin(), times.end());
    std::printf("the %lld processes above\n  p50 %lld  p99 %lld  max %lld us\n",
                static_cast<long long>(found), static_cast<long long>(times[500]),
                static_cast<long long>(times[990]), static_cast<long long>(times.last()));
    std::fflush(stdout);
}

} // namespace

int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const int given = argc > 1 ? QByteArray(argv[1]).toInt() : 0;
    const int count = given > 0 ? given : 200;
    measureAncestors();
    const bool done = measure("one at a time, 2 KB", count, 1, 2000, true) &&
                      measure("one at a time, 100 KB", count, 1, 100000, true) &&
                      measure("four at a time, 2 KB", count, 4, 2000, true) &&
                      measure("no Reporter, 2 KB", count, 1, 2000, false);
    return done ? 0 : 1;
}
