#include "platform/core/ServiceControl.h"

#include <QDeadlineTimer>
#include <QThread>

#include <windows.h>

#include <array>
#include <cstddef>
#include <type_traits>
#include <vector>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

struct HandleCloser {
    void operator()(SC_HANDLE handle) const { CloseServiceHandle(handle); }
};
using Handle = std::unique_ptr<std::remove_pointer_t<SC_HANDLE>, HandleCloser>;

// A little more than the service may take (ServiceStates.h).
constexpr auto kStartTime = 11min;
constexpr auto kStopTime = 70s;
constexpr auto kLookEvery = 100ms;
// Before it is started again after a failure, in ms: the first time, the second, and from then on.
// After a day without one it begins anew.
constexpr std::array<DWORD, 3> kRestartAfter{5 * 1000, 60 * 1000, 5 * 60 * 1000};
constexpr DWORD kForgetFailuresAfter = 24 * 60 * 60; // seconds
// What Windows leaves it when the computer shuts down, in ms.
constexpr DWORD kShutdownTime = 30 * 1000;

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

QString describe(DWORD code)
{
    if (code == ERROR_SERVICE_MARKED_FOR_DELETE)
        return u"it is being removed. Close every window that shows it, such as Services and Task "
               "Manager, and try again"_s;
    return qt_error_string(static_cast<int>(code)).trimmed();
}

bool failed(QString *error, DWORD code = GetLastError())
{
    *error = describe(code);
    return false;
}

Handle openManager(DWORD access)
{
    return Handle(OpenSCManagerW(nullptr, nullptr, access));
}

Handle openService(const QString &name, DWORD access)
{
    const Handle manager = openManager(SC_MANAGER_CONNECT);
    if (!manager)
        return nullptr;
    const SC_HANDLE service = OpenServiceW(manager.get(), wide(name), access);
    const DWORD code = GetLastError(); // before the manager is closed
    Handle owned(service);
    SetLastError(code);
    return owned;
}

std::optional<SERVICE_STATUS_PROCESS> statusOf(const Handle &service)
{
    SERVICE_STATUS_PROCESS status{};
    DWORD size = 0;
    if (!QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO,
                              reinterpret_cast<BYTE *>(&status), sizeof status, &size))
        return std::nullopt;
    return status;
}

QString failureOf(const SERVICE_STATUS_PROCESS &status)
{
    switch (status.dwWin32ExitCode) {
    case NO_ERROR:
    case ERROR_SERVICE_NEVER_STARTED:
        return {};
    case ERROR_SERVICE_SPECIFIC_ERROR:
        return u"it ended with %1, and its log says why"_s.arg(status.dwServiceSpecificExitCode);
    default:
        return describe(status.dwWin32ExitCode);
    }
}

QString commandOf(const Handle &service)
{
    DWORD size = 0;
    QueryServiceConfigW(service.get(), nullptr, 0, &size);
    std::vector<std::max_align_t> buffer(size / sizeof(std::max_align_t) + 1);
    const auto config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(buffer.data());
    if (!QueryServiceConfigW(service.get(), config, size, &size))
        return {};
    return QString::fromWCharArray(config->lpBinaryPathName);
}

template <typename Info>
bool configure(const Handle &service, DWORD level, Info info)
{
    return ChangeServiceConfig2W(service.get(), level, &info) != FALSE;
}

// What making a service has no place for.
bool setDetails(const Handle &service, const QString &description)
{
    std::wstring text = description.toStdWString();
    if (!configure(service, SERVICE_CONFIG_DESCRIPTION, SERVICE_DESCRIPTIONW{text.data()}))
        return false;

    std::array<SC_ACTION, kRestartAfter.size()> actions{};
    for (std::size_t i = 0; i < actions.size(); ++i)
        actions[i] = {SC_ACTION_RESTART, kRestartAfter[i]};
    SERVICE_FAILURE_ACTIONSW failures{};
    failures.dwResetPeriod = kForgetFailuresAfter;
    failures.cActions = static_cast<DWORD>(actions.size());
    failures.lpsaActions = actions.data();
    if (!configure(service, SERVICE_CONFIG_FAILURE_ACTIONS, failures))
        return false;
    // Also after a failure that it told of, such as a port in use, and not only after a crash.
    if (!configure(service, SERVICE_CONFIG_FAILURE_ACTIONS_FLAG,
                   SERVICE_FAILURE_ACTIONS_FLAG{TRUE}))
        return false;

    // Without this list its account may act as a user that connects to it, a right that programs
    // have turned into those of SYSTEM. Nothing here needs it. The one left lets the service reach
    // its files below folders that it may not open. The list ends with an empty name.
    wchar_t privileges[] = L"SeChangeNotifyPrivilege\0";
    if (!configure(service, SERVICE_CONFIG_REQUIRED_PRIVILEGES_INFO,
                   SERVICE_REQUIRED_PRIVILEGES_INFOW{privileges}))
        return false;
    return configure(service, SERVICE_CONFIG_PRESHUTDOWN_INFO,
                     SERVICE_PRESHUTDOWN_INFO{kShutdownTime});
}

class SystemServices : public ServiceControl
{
public:
    std::optional<ServiceInfo> find(const QString &name, QString *error) const override
    {
        error->clear();
        const Handle service = openService(name, SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
        if (!service) {
            if (const DWORD code = GetLastError(); code != ERROR_SERVICE_DOES_NOT_EXIST)
                failed(error, code);
            return std::nullopt;
        }
        const auto status = statusOf(service);
        if (!status) {
            failed(error);
            return std::nullopt;
        }
        ServiceInfo info;
        info.command = commandOf(service);
        info.processId = status->dwProcessId;
        switch (status->dwCurrentState) {
        case SERVICE_STOPPED:
            info.failure = failureOf(*status);
            break;
        case SERVICE_START_PENDING:
            info.state = ServiceInfo::State::Starting;
            break;
        case SERVICE_STOP_PENDING:
            info.state = ServiceInfo::State::Stopping;
            break;
        default:
            info.state = ServiceInfo::State::Running;
        }
        return info;
    }

    bool set(const ServiceDefinition &wanted, QString *error) override
    {
        const Handle manager = openManager(SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
        if (!manager)
            return failed(error);
        const QString account = serviceAccount(wanted.name);
        Handle service(CreateServiceW(
            manager.get(), wide(wanted.name), wide(wanted.title), SERVICE_ALL_ACCESS,
            SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
            wide(wanted.command), nullptr, nullptr, nullptr, wide(account), nullptr));
        const bool isNew = service != nullptr;
        if (!isNew) {
            if (const DWORD code = GetLastError(); code != ERROR_SERVICE_EXISTS)
                return failed(error, code);
            service.reset(OpenServiceW(manager.get(), wide(wanted.name), SERVICE_ALL_ACCESS));
            if (!service ||
                !ChangeServiceConfigW(service.get(), SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
                                      SERVICE_ERROR_NORMAL, wide(wanted.command), nullptr, nullptr,
                                      nullptr, wide(account), nullptr, wide(wanted.title)))
                return failed(error);
        }
        if (setDetails(service, wanted.description))
            return true;
        failed(error);
        if (isNew) // never one that is half set up
            DeleteService(service.get());
        return false;
    }

    bool start(const QString &name, QString *error) override
    {
        const Handle service = openService(name, SERVICE_START | SERVICE_QUERY_STATUS);
        if (!service)
            return failed(error);
        if (!StartServiceW(service.get(), 0, nullptr)) {
            if (const DWORD code = GetLastError(); code != ERROR_SERVICE_ALREADY_RUNNING)
                return failed(error, code);
        }
        const QDeadlineTimer deadline(kStartTime);
        while (const auto status = statusOf(service)) {
            if (status->dwCurrentState == SERVICE_RUNNING)
                return true;
            if (status->dwCurrentState == SERVICE_STOPPED) {
                *error = failureOf(*status);
                if (error->isEmpty())
                    *error = u"it stopped again at once"_s;
                return false;
            }
            if (deadline.hasExpired()) {
                *error = u"it has not finished starting yet"_s;
                return false;
            }
            QThread::sleep(kLookEvery);
        }
        return failed(error);
    }

    bool stop(const QString &name, QString *error) override
    {
        const Handle service = openService(name, SERVICE_STOP | SERVICE_QUERY_STATUS);
        if (!service)
            return failed(error);
        const QDeadlineTimer deadline(kStopTime);
        while (const auto status = statusOf(service)) {
            if (status->dwCurrentState == SERVICE_STOPPED)
                return true;
            // One that is starting takes it only once it runs.
            SERVICE_STATUS now{};
            if (status->dwCurrentState == SERVICE_RUNNING &&
                !ControlService(service.get(), SERVICE_CONTROL_STOP, &now)) {
                const DWORD code = GetLastError();
                if (code != ERROR_SERVICE_NOT_ACTIVE && code != ERROR_SERVICE_CANNOT_ACCEPT_CTRL)
                    return failed(error, code);
            }
            if (deadline.hasExpired()) {
                *error = u"it has not stopped yet"_s;
                return false;
            }
            QThread::sleep(kLookEvery);
        }
        return failed(error);
    }

    bool remove(const QString &name, QString *error) override
    {
        const Handle service = openService(name, DELETE);
        return (service && DeleteService(service.get())) || failed(error);
    }
};

} // namespace

std::unique_ptr<ServiceControl> systemServices()
{
    return std::make_unique<SystemServices>();
}

} // namespace highraven
