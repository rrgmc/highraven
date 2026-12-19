#include "platform/core/StopSignals.h"

#include <QMutex>

#include <windows.h>

namespace highraven
{

namespace
{

// The system calls the handler on a thread of its own.
QMutex s_mutex;
StopSignals *s_instance = nullptr;

BOOL WINAPI onControl(DWORD event)
{
    {
        const QMutexLocker locker(&s_mutex);
        if (!s_instance)
            return FALSE;
        QMetaObject::invokeMethod(s_instance, &StopSignals::stopRequested, Qt::QueuedConnection);
    }
    // After a closing console's handler returns, the process is ended. Stay here while the program
    // stops by itself; the system waits about five seconds.
    if (event == CTRL_CLOSE_EVENT || event == CTRL_LOGOFF_EVENT || event == CTRL_SHUTDOWN_EVENT)
        Sleep(INFINITE);
    return TRUE;
}

} // namespace

struct StopSignals::Private {
};

StopSignals::StopSignals(QObject *parent) : QObject(parent)
{
    const QMutexLocker locker(&s_mutex);
    Q_ASSERT(!s_instance);
    s_instance = this;
    SetConsoleCtrlHandler(onControl, TRUE);
}

StopSignals::~StopSignals()
{
    const QMutexLocker locker(&s_mutex);
    SetConsoleCtrlHandler(onControl, FALSE);
    s_instance = nullptr;
}

} // namespace highraven
