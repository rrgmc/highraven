#include "platform/core/ProcessWatch.h"

#include "platform/core/ProcessWait.h"

#include <QHash>
#include <QTimer>

#include <chrono>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

constexpr auto kLookInterval = 5s;

class SystemProcessWatch : public ProcessWatch
{
public:
    SystemProcessWatch()
    {
        m_look.setInterval(kLookInterval);
        m_look.callOnTimeout(this, &SystemProcessWatch::lookAtAll);
    }

    void watch(const ProcessIdentity &process) override
    {
        if (m_processes.contains(process))
            return;
        m_processes.insert(process, nullptr);
        QMetaObject::invokeMethod(this, [this, process] { begin(process); }, Qt::QueuedConnection);
    }

    void forget(const ProcessIdentity &process) override { m_processes.remove(process); }

private:
    void begin(const ProcessIdentity &process)
    {
        if (!m_processes.contains(process))
            return;
        const ProcessState state = stateOf(process);
        if (state == ProcessState::Gone) {
            end(process, {});
            return;
        }
        if (state == ProcessState::Running) {
            if (std::shared_ptr<ProcessWait> wait = ProcessWait::of(process)) {
                connect(wait.get(), &ProcessWait::over, this,
                        [this, process](const QDateTime &at) { end(process, at); });
                m_processes.insert(process, std::move(wait));
                return;
            }
        }
        if (!m_look.isActive())
            m_look.start();
    }

    void lookAtAll()
    {
        bool isAnyLeft = false;
        const QList<ProcessIdentity> all = m_processes.keys();
        for (const ProcessIdentity &process : all) {
            if (m_processes.value(process))
                continue; // the system tells
            if (stateOf(process) == ProcessState::Gone)
                end(process, QDateTime::currentDateTimeUtc());
            else
                isAnyLeft = true;
        }
        if (!isAnyLeft)
            m_look.stop();
    }

    void end(const ProcessIdentity &process, const QDateTime &at)
    {
        // Its wait can be the one that calls, so it goes later.
        if (const auto wait = m_processes.take(process))
            QMetaObject::invokeMethod(this, [wait] {}, Qt::QueuedConnection);
        emit ended(process, at);
    }

    // Each with the system's wait, or null where this has to look.
    QHash<ProcessIdentity, std::shared_ptr<ProcessWait>> m_processes;
    QTimer m_look;
};

} // namespace

std::unique_ptr<ProcessWatch> systemProcessWatch()
{
    return std::make_unique<SystemProcessWatch>();
}

} // namespace highraven
