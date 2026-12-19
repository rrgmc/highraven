#include "platform/core/ProcessTree.h"

#include <csignal>

#include <unistd.h>

namespace highraven
{

struct ProcessTree::Private {
    QProcess &process;
    QMetaObject::Connection started;
    pid_t group = 0;
};

ProcessTree::ProcessTree(QProcess &process) : d(new Private{process, {}, 0})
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
    // The group keeps its number, and no other takes it, while anything in it runs.
    if (d->group > 0)
        ::kill(-d->group, SIGKILL);
    d->group = 0;
}

void ProcessTree::setRawArguments(QProcess &, const QString &) {}

} // namespace highraven
