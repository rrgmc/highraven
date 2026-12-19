#include "platform/core/ProcessTree.h"

#include <csignal>

#include <unistd.h>

namespace highraven
{

struct ProcessTree::Private {
    QProcess &process;
    QMetaObject::Connection started;
    pid_t group = 0;
    bool ended = false;
};

ProcessTree::ProcessTree(QProcess &process) : d(new Private{process, {}, 0, false})
{
    process.setChildProcessModifier([] { ::setpgid(0, 0); });
    d->started = QObject::connect(&process, &QProcess::started, &process, [this] {
        d->group = static_cast<pid_t>(d->process.processId());
    });
}

ProcessTree::~ProcessTree()
{
    QObject::disconnect(d->started);
    end();
}

void ProcessTree::end()
{
    if (d->ended)
        return;
    d->ended = true;
    if (d->group > 0) {
        // The group keeps its number, and no other takes it, while anything in it runs.
        ::kill(-d->group, SIGKILL);
    } else if (const auto child = static_cast<pid_t>(d->process.processId()); child > 0) {
        // It runs, but its started() waits for the event loop. It may not have made its group yet,
        // so it goes first: after that it can start nothing that the group would miss.
        ::kill(child, SIGKILL);
        ::kill(-child, SIGKILL);
    }
}

void ProcessTree::setRawArguments(QProcess &, const QString &) {}

} // namespace highraven
