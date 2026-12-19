#pragma once

#include "platform/core/InstanceLock.h"

#include <QStringList>

#include <memory>

namespace highraven
{

// Moves a collector to the folder of another copy, such as from its user's home folder to the
// service. With its key it is still the same collector, so no computer has to be paired again.
// What was there is set aside and not deleted.
class CollectorMove
{
public:
    // Looks whether it can be done, and keeps the collector of `from` from starting meanwhile.
    // Nothing when there is none, when it runs, or when its folder is not the user's own. For that
    // question, call it before workForService() (platform/core/Administrator.h).
    static std::unique_ptr<CollectorMove> prepare(const AppPaths &from, QString *error);

    // Fails when `to` has a collector already. Takes back what it has copied then.
    bool copyTo(const AppPaths &to, QString *error);
    // Deletes the copies again. The old collector is as it was.
    void takeBack();
    // Puts the old files in a folder beside them, so that a collector that starts there is a new
    // one. Two with the same key would each get a part of the events. Gives that folder, or on
    // failure nothing.
    QString setAside(QString *error);

private:
    explicit CollectorMove(const AppPaths &from);

    const QString m_folder;
    InstanceLock m_lock;
    QStringList m_copies;
};

} // namespace highraven
