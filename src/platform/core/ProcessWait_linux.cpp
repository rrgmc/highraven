#include "platform/core/ProcessWait.h"

#include <QSocketNotifier>

#include <sys/syscall.h>
#include <unistd.h>

// Since Linux 5.3, with the same number everywhere but on Alpha.
#ifndef SYS_pidfd_open
#define SYS_pidfd_open 434
#endif

namespace highraven
{

namespace
{

class PidfdWait : public ProcessWait
{
public:
    explicit PidfdWait(int file) : m_file(file), m_notifier(file, QSocketNotifier::Read)
    {
        connect(&m_notifier, &QSocketNotifier::activated, this, [this] {
            m_notifier.setEnabled(false);
            emit over(QDateTime::currentDateTimeUtc());
        });
    }
    ~PidfdWait() override
    {
        m_notifier.setEnabled(false); // before its file goes
        ::close(m_file);
    }

private:
    int m_file;
    QSocketNotifier m_notifier;
};

} // namespace

std::unique_ptr<ProcessWait> ProcessWait::of(const ProcessIdentity &process)
{
    // An older system does not have it, and a container can forbid it.
    const int file =
        static_cast<int>(::syscall(SYS_pidfd_open, static_cast<pid_t>(process.id), 0U));
    if (file < 0)
        return nullptr;
    auto wait = std::make_unique<PidfdWait>(file);
    // The ID can have gone to another process before that.
    if (stateOf(process) != ProcessState::Running)
        return nullptr;
    return wait;
}

} // namespace highraven
