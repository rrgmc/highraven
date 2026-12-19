#include "platform/core/ServiceRun.h"

#include <QCoreApplication>

#include <windows.h>

#include <condition_variable>
#include <string>
#include <thread>

namespace highraven
{

namespace
{

// Windows calls back with no pointer of ours, and there is one service in the process.
struct Service {
    std::wstring name;
    SERVICE_STATUS_HANDLE handle = nullptr;
    ServiceStates states{[this](const ServiceStates::Report &report) { tell(report); }};

    std::mutex mutex;
    std::condition_variable changed;
    bool isCalled = false;  // the service manager wants it
    bool isRefused = false; // there is none
    bool isOver = false;

    void tell(const ServiceStates::Report &report) const;
};
Service *s_service = nullptr;

DWORD toWindows(ServiceStates::State state)
{
    switch (state) {
    case ServiceStates::State::Starting:
        return SERVICE_START_PENDING;
    case ServiceStates::State::Running:
        return SERVICE_RUNNING;
    case ServiceStates::State::Stopping:
        return SERVICE_STOP_PENDING;
    case ServiceStates::State::Stopped:
        break;
    }
    return SERVICE_STOPPED;
}

void Service::tell(const ServiceStates::Report &report) const
{
    SERVICE_STATUS status{};
    status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    status.dwCurrentState = toWindows(report.state);
    if (report.takesStop)
        status.dwControlsAccepted =
            SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_PRESHUTDOWN | SERVICE_ACCEPT_SHUTDOWN;
    if (report.exitCode != 0) {
        status.dwWin32ExitCode = ERROR_SERVICE_SPECIFIC_ERROR;
        status.dwServiceSpecificExitCode = report.exitCode;
    }
    status.dwCheckPoint = report.checkPoint;
    status.dwWaitHint = static_cast<DWORD>(report.wait.count());
    SetServiceStatus(handle, &status);
}

DWORD WINAPI onControl(DWORD control, DWORD, void *, void *)
{
    switch (control) {
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_PRESHUTDOWN: // comes first, and leaves more time
    case SERVICE_CONTROL_SHUTDOWN:
        if (s_service->states.stopping())
            QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
        return NO_ERROR;
    case SERVICE_CONTROL_INTERROGATE:
        return NO_ERROR;
    default:
        return ERROR_CALL_NOT_IMPLEMENTED;
    }
}

// A service that is a console program gets these as well: one when any user signs out, which is no
// reason to end, and one after the shutdown that it was told of above. Without this they end it.
BOOL WINAPI onConsole(DWORD event)
{
    return event == CTRL_LOGOFF_EVENT || event == CTRL_SHUTDOWN_EVENT;
}

// On a thread of Windows'. The work is in the main thread, where Qt wants it, so this one only
// keeps the service manager informed.
void WINAPI serviceMain(DWORD, LPWSTR *)
{
    Service &service = *s_service;
    service.handle = RegisterServiceCtrlHandlerExW(service.name.c_str(), onControl, nullptr);
    if (service.handle)
        service.states.starting();
    std::unique_lock locker(service.mutex);
    service.isCalled = service.handle != nullptr;
    service.isRefused = !service.isCalled;
    service.changed.notify_all();
    while (!service.changed.wait_for(locker, ServiceStates::kBeatEvery,
                                     [&service] { return service.isOver || service.isRefused; }))
        service.states.beat();
}

} // namespace

bool runAsService(const QString &name, const std::function<quint32(ServiceStates &)> &work)
{
    Service service;
    service.name = name.toStdWString();
    s_service = &service;

    // Blocks until the service has stopped.
    std::thread dispatcher([&service] {
        const SERVICE_TABLE_ENTRYW table[] = {{service.name.data(), serviceMain},
                                              {nullptr, nullptr}};
        if (StartServiceCtrlDispatcherW(table))
            return;
        const std::lock_guard locker(service.mutex);
        service.isRefused = true;
        service.changed.notify_all();
    });

    bool isCalled = false;
    {
        std::unique_lock locker(service.mutex);
        service.changed.wait(locker, [&service] { return service.isCalled || service.isRefused; });
        isCalled = service.isCalled;
    }
    if (isCalled) {
        SetConsoleCtrlHandler(onConsole, TRUE);
        service.states.stopped(work(service.states));
        const std::lock_guard locker(service.mutex);
        service.isOver = true;
        service.changed.notify_all();
    }
    dispatcher.join();
    s_service = nullptr;
    return isCalled;
}

} // namespace highraven
