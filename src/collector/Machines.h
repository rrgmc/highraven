#pragma once

#include "collector/Access.h"
#include "collector/MachineStore.h"
#include "protocol/Machine.h"
#include "secure/CollectorPairing.h"

#include <QObject>

#include <functional>

namespace highraven
{

// The machines that this collector is paired with: their list, their tokens, and when each was last
// heard from. A change that the database refuses throws a StoreError, and changes nothing.
class Machines : public QObject
{
    Q_OBJECT

public:
    using Clock = std::function<Time()>;

    Machines(Store &store, Clock clock, QObject *parent = nullptr);

    bool isEmpty() const; // also of removed ones: no machine was ever paired
    QList<Machine> list(qint64 asking = 0) const;

    // For CollectorPairing. The collector's own machine has one entry: when it pairs again, as
    // after losing its file, the new one takes the place of the old.
    void add(const PairedMachine &machine);
    // Its tokens stop working at once. False when there is no such machine.
    bool remove(qint64 id);

    void setOwner(const TokenHash &token);
    // Also notes that the machine was heard from.
    Access accessOf(const QByteArray &authorization, bool isFromHere);

signals:
    void changed(); // the list, but not only when one was last heard from
    void removed(qint64 id);

private:
    void renewAccess();

    MachineStore m_store;
    Store &m_database;
    const Clock m_clock;
    QList<MachineStore::Row> m_rows;
    QHash<qint64, Time> m_stored; // the times of `lastHeard` that the database has
    AccessList m_access;
    TokenHash m_owner;
};

} // namespace highraven
