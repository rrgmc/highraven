#pragma once

#include "platform/core/AppPaths.h"

#include <QString>
#include <QStringList>

#include <memory>
#include <optional>

namespace highraven
{

// A Windows service as it is set up. The rest is the same for each: it starts with the computer,
// has an account of its own, and is started again after a failure.
struct ServiceDefinition {
    QString name;        // "HighRavenCollector"
    QString title;       // for people
    QString description; // likewise
    QString command;     // see serviceCommand()
};

struct ServiceInfo {
    enum class State { Stopped, Starting, Running, Stopping };
    State state = State::Stopped;
    quint32 processId = 0;
    QString failure; // why it stopped the last time; empty when it was asked to
    QString command;
};

// The system's list of services. An interface, so that what we do with it can be tested.
//
// On failure each gives false, or nothing, and says why in `error`.
class ServiceControl
{
public:
    virtual ~ServiceControl() = default;

    // Needs no administrator, unlike the rest. With no such service, gives nothing and an empty
    // `error`.
    virtual std::optional<ServiceInfo> find(const QString &name, QString *error) const = 0;
    // Makes it, or puts the one that is there right.
    virtual bool set(const ServiceDefinition &service, QString *error) = 0;
    // Waits until it runs. True as well when it did.
    virtual bool start(const QString &name, QString *error) = 0;
    // Waits until it has stopped. True as well when it did not run.
    virtual bool stop(const QString &name, QString *error) = 0;
    virtual bool remove(const QString &name, QString *error) = 0;
};

// The command line of a service. The program is always in quotes: without them Windows tries
// "C:\Program.exe" first for one in "C:\Program Files".
QString serviceCommand(const QString &program, const QStringList &arguments);

// The account that Windows itself makes for a service: without a password, and shared with no other
// service or user. Its ID is worked out from the name, so it is known before the service is there.
QString serviceAccount(const QString &service);
QString serviceAccountSid(const QString &service);

// "HighRavenCollector": the service of this computer's collector. A test copy's has a name of its
// own, with the mark of its folder.
QString collectorServiceName(const AppPaths &paths);

// Windows' own. Windows only.
std::unique_ptr<ServiceControl> systemServices();

} // namespace highraven
