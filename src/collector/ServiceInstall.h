#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/ServiceControl.h"

#include <QString>
#include <QStringList>

#include <functional>

namespace highraven
{

class CollectorMove;

// Where the service of a collector has its things (docs/collector.md, "The Windows service").
struct ServicePlaces {
    QString source;   // the folder of the program that runs the command
    QString programs; // the folder of the service's own copy
    AppPaths data;

    // "HighRavenCollector", or a name of its own for a test copy.
    QString name() const;
    QString title() const;
    QString program() const; // in `programs`
};

// Sets up the collector as a Windows service, and removes it again. The steps only: what they do to
// the system goes through ServiceControl, and who may take them is the command's question.
//
// The service has a copy of the program in a folder that only administrators can change. One that
// ran the user's copy would give its rights to every program of the user, which could put another
// file there. The copy also goes on while the user's is upgraded or removed.
class ServiceInstall
{
public:
    // Whether a program starts at all, before it takes the place of one that does.
    using Try = std::function<bool(const QString &program, QString *error)>;

    ServiceInstall(ServicePlaces places, ServiceControl &services, Try tryProgram);

    // Also brings an installed one to this version. It runs when this gives true. `move` may be
    // null. On failure says why in `error`, and the service that was there goes on.
    bool install(CollectorMove *move, QString *error);
    // The data stays. `left` is the folder of the program when it could not be deleted, as when
    // this very program runs from it.
    bool uninstall(QString *left, QString *error);

private:
    bool isOwnCopy() const; // the command was given to the service's program itself
    bool copyPrograms(QString *error);
    bool putInPlace(QString *error);

    const ServicePlaces m_places;
    ServiceControl &m_services;
    const Try m_try;
};

// The files that the headless collector needs of the folder it is in, as relative paths. Nothing
// when one is missing that it cannot do without, as in a build folder.
QStringList serviceFiles(const QString &folder, QString *error);

} // namespace highraven
