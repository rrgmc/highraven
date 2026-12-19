#include "reporter/Liveness.h"

#include "platform/core/ProcessWatch.h"
#include "reporter/Log.h"
#include "reporter/SessionCache.h"
#include "reporter/SessionQueues.h"

#include <QPointer>

#include <utility>

namespace highraven
{

Liveness::Liveness(SessionCache &cache, SessionQueues &queues, std::unique_ptr<ProcessWatch> watch,
                   AfterEvents afterEvents, const Options &options, QObject *parent)
    : QObject(parent),
      m_cache(cache),
      m_queues(queues),
      m_watch(std::move(watch)),
      m_afterEvents(std::move(afterEvents)),
      m_options(options)
{
    connect(m_watch.get(), &ProcessWatch::ended, this, &Liveness::processEnded);
    m_again.setInterval(m_options.again);
    m_again.callOnTimeout(this, [this] {
        const QList<ProcessIdentity> all = m_gone.keys();
        for (const ProcessIdentity &process : all)
            endSessions(process);
    });
}

Liveness::~Liveness() = default;

void Liveness::start()
{
    connect(&m_queues, &SessionQueues::processesChanged, this, &Liveness::follow);
    follow();
}

void Liveness::follow()
{
    QSet<ProcessIdentity> now;
    const QStringList keys = m_cache.keys();
    for (const QString &key : keys) {
        if (const auto &process = m_cache.find(key)->process)
            now.insert(*process);
    }
    const QSet<ProcessIdentity> before = std::exchange(m_processes, now);
    for (const ProcessIdentity &process : before - now) {
        m_watch->forget(process);
        m_gone.remove(process);
    }
    for (const ProcessIdentity &process : now - before)
        m_watch->watch(process);
    if (m_gone.isEmpty())
        m_again.stop();
}

void Liveness::processEnded(const ProcessIdentity &process, const QDateTime &at)
{
    if (!m_processes.contains(process))
        return;
    m_gone.insert(process, {at.isValid() ? at : QDateTime::currentDateTimeUtc(), at.isValid()});
    QTimer::singleShot(m_options.settle, this, [this, process] { endSessions(process); });
    m_again.start();
}

void Liveness::endSessions(const ProcessIdentity &process)
{
    // What was spooled or is on its way happened before the end, or shows that the session goes on
    // in another process.
    m_afterEvents([self = QPointer(this), process] {
        if (!self || !self->m_gone.contains(process))
            return;
        const Gone gone = self->m_gone.value(process);
        const QStringList keys = self->m_cache.keys();
        for (const QString &key : keys) {
            if (self->m_cache.find(key)->process == process)
                self->m_queues.endSession(key, process, gone.at, gone.known);
        }
    });
}

} // namespace highraven
