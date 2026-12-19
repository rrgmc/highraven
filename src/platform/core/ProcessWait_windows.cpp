#include "platform/core/ProcessWait.h"

#include <QTimeZone>
#include <QWinEventNotifier>

#include <windows.h>

namespace highraven
{

namespace
{

constexpr qint64 kTicksToUnix = 116444736000000000LL; // from 1601, in units of 100 ns

qint64 ticksOf(const FILETIME &time)
{
    return (static_cast<qint64>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

class HandleWait : public ProcessWait
{
public:
    explicit HandleWait(HANDLE process) : m_process(process), m_notifier(process)
    {
        connect(&m_notifier, &QWinEventNotifier::activated, this, [this] {
            m_notifier.setEnabled(false);
            emit over(endTime());
        });
    }
    ~HandleWait() override
    {
        m_notifier.setEnabled(false); // before its handle goes
        CloseHandle(m_process);
    }

private:
    QDateTime endTime() const
    {
        FILETIME created, ended, kernel, user;
        if (!GetProcessTimes(m_process, &created, &ended, &kernel, &user) || ticksOf(ended) == 0)
            return QDateTime::currentDateTimeUtc();
        return QDateTime::fromMSecsSinceEpoch((ticksOf(ended) - kTicksToUnix) / 10000,
                                              QTimeZone::UTC);
    }

    HANDLE m_process;
    QWinEventNotifier m_notifier;
};

} // namespace

std::unique_ptr<ProcessWait> ProcessWait::of(const ProcessIdentity &process)
{
    const HANDLE handle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                                      static_cast<DWORD>(process.id));
    if (!handle)
        return nullptr;
    auto wait = std::make_unique<HandleWait>(handle);
    // The ID cannot go to another process while the handle is open.
    if (stateOf(process) != ProcessState::Running)
        return nullptr;
    return wait;
}

} // namespace highraven
