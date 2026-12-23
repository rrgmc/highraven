#pragma once

#include "collector/Access.h"
#include "collector/MachineStore.h"
#include "protocol/Machine.h"
#include "secure/CollectorPairing.h"

#include <QObject>

#include <functional>
#include <optional>

namespace highraven
{

// The machines that this collector is paired with, and the viewers, phones and tablets: their list,
// their tokens, and when each was last heard from. A change that the database refuses throws a
// StoreError, and changes nothing.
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

    // Whether its collector may be a secondary of this one (docs/protocol.md, "A secondary's
    // token").
    struct Secondary {
        bool isAllowed = false;
        QByteArray token; // a new one, when it is allowed
    };
    // The machine asks to work as a secondary. Once it may, each time gives a new token, which
    // takes the place of the last. Nothing when there is no such machine, or for a viewer, which
    // has no collector.
    std::optional<Secondary> askSecondary(qint64 id);
    // The owner's yes, or taking it back: then its token stops working at once. Also when it did
    // not ask. Nothing when there is no such machine or it is a viewer, or else the machine as
    // list() has it.
    std::optional<Machine> allowSecondary(qint64 id, bool allow);

    void setOwner(const TokenHash &token);
    // Also notes that the machine was heard from.
    Access accessOf(const QByteArray &authorization, bool isFromHere);

    // What a primary prepares for its secondaries to take its place (docs/protocol.md, "Moving to a
    // new primary"). Both lists have one revision, which grows with every change of either: a
    // machine paired or removed, one that may be a secondary or no more, or a collector that names
    // itself anew. It is the clock in milliseconds at the change, or one more than the last.
    // Viewers are in neither, and change no revision: a phone pairs again with a new primary.
    qint64 successorsRevision() const { return m_revision; }
    // Each machine that may be a secondary now, holds a token for it, and has named its collector.
    Successors successors() const;
    // Each machine that is paired now, for the secondaries; `primary` is this collector.
    SuccessorMachines successorMachines(const Successor &primary) const;
    // The secondary's collector of that machine names itself. False when there is no such machine.
    bool nameCollector(qint64 id, const Successor &collector);
    // The collector that the machine named, while it may be a secondary and holds a token for it.
    std::optional<Successor> collectorOf(qint64 id) const;
    // Whether that one is paired, and a viewer.
    bool isViewer(qint64 id) const;
    // Whether that one is paired, and the collector's own computer.
    bool isLocal(qint64 id) const;
    // When it was paired; kNoTime for no such machine.
    Time pairedAt(qint64 id) const;
    // Whether the collector's own computer is paired with it: it has a Watcher beside it.
    bool hasLocal() const;
    // Whether a phone or tablet is paired: somebody has the app.
    bool hasViewer() const;
    // Grows the revision with no change of either list, as a primary that steps down does one last
    // time (docs/protocol.md, "Stepping down"), so that its successor asks for the list again.
    void growRevision();

    // Of a secondary: its primary's machines, as it gave them last. It accepts nobody by them while
    // it is a secondary.
    std::optional<SuccessorMachines> primaryMachines() const { return m_primaryMachines; }
    // In place of those, when the list is of a greater revision, or of another primary. False when
    // it is not kept.
    bool keepPrimaryMachines(const SuccessorMachines &machines);
    // Taken back or removed, it keeps none.
    void dropPrimaryMachines();

    // Of a new primary (docs/protocol.md, "A computer moving"): the machines of the primary that it
    // took the place of, as it gave them last, with whether each has moved here.
    using OldMachine = MachineStore::OldMachine;
    QList<OldMachine> oldMachines() const { return m_store.oldMachines(); }
    // Those that have not moved yet, as list() has a machine, with `from` and their place in the
    // list for an ID: "from Home, has not moved yet".
    QList<Machine> waiting() const;
    // A computer of the old primary moves here, as `machine`, with its new tokens: in one
    // transaction with noting that the one at `position` has moved. Gives its ID.
    qint64 addMoved(const PairedMachine &machine, qint64 position);
    // One that was paired here already has moved.
    void noteMoved(qint64 position);
    // Its owner removes one that has not moved. False when there is no such one.
    bool forgetWaiting(qint64 position);

signals:
    // The list, but not only when one was last heard from; also those that have not moved yet.
    void changed();
    void removed(qint64 id);
    // The token of its collector was taken back, or another took its place: the streams that it
    // opened end.
    void secondaryRevoked(qint64 id);
    // successorsRevision() has grown.
    void successorsChanged();

private:
    // Adds it, and does `alsoNow` in the same transaction. Gives its ID.
    qint64 store(const PairedMachine &machine, const std::function<void()> &alsoNow);
    // The one that is paired with that ID, or null.
    MachineStore::Row *find(qint64 id);
    // The same, but null for a viewer.
    MachineStore::Row *findMachine(qint64 id);
    // Stores `row` in place of the one with its ID, which find() gave.
    void changeSecondary(MachineStore::Row &old, const MachineStore::Row &row);
    void renewAccess();
    // The revision of a change now, which is stored with it.
    qint64 nextRevision() const;
    void setRevision(qint64 revision);

    MachineStore m_store;
    Store &m_database;
    const Clock m_clock;
    QList<MachineStore::Row> m_rows;
    QHash<qint64, Time> m_stored; // the times of `lastHeard` that the database has
    AccessList m_access;
    TokenHash m_owner;
    qint64 m_revision = 0;
    std::optional<SuccessorMachines> m_primaryMachines;
};

} // namespace highraven
