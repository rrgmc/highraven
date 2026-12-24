#pragma once

#include "paired/Successors.h"
#include "protocol/Machine.h"
#include "secure/Tokens.h"

#include <QList>

namespace highraven
{

class Store;

// The table of the paired machines. Every function throws a StoreError when the database fails.
class MachineStore
{
public:
    struct Row {
        qint64 id = 0;
        QString name;
        TokenHash watcherToken;
        TokenHash uiToken;
        bool isLocal = false;
        Time pairedAt{};
        Time lastHeard{};
        Time removedAt{}; // kNoTime while it is paired
        // Whether its collector is a secondary of this one (docs/protocol.md, "A secondary's
        // token"): "asked", "allowed", or empty for neither.
        QString secondary{};
        TokenHash collectorToken{};        // null but for one that is allowed and has collected it
        TokenHash revokedCollectorToken{}; // the last one that was taken back
        // The name and key of its collector, as it named them with that token
        // (docs/protocol.md, "Moving to a new primary"). Nothing until it does.
        std::optional<Successor> collector{};
        // A phone or tablet (docs/protocol.md, "A viewer's token"). Its only token is this one,
        // and the two of a machine are null.
        bool isViewer = false;
        TokenHash viewerToken{};
    };

    // Of a new primary: a machine of the primary that it took the place of, from the list that one
    // gave it last (docs/protocol.md, "A computer moving").
    struct OldMachine {
        qint64 position = 0; // its ID in the list, for its owner to remove it
        SuccessorMachines::Machine machine;
        Time movedAt{}; // kNoTime while it has not moved here
    };

    explicit MachineStore(Store &store) : m_store(store) {}

    // With the removed ones, oldest first.
    QList<Row> load() const;
    // Gives its ID.
    qint64 add(const Row &row);
    // Keeps the row, so that the machine can be told, and its ID is never used again. What it said
    // of its accounts' plans goes. Within a Transaction.
    void remove(qint64 id, Time now);
    void setLastHeard(qint64 id, Time time);
    // Its `secondary`, the hashes of its collector's token, and its collector.
    void setSecondary(const Row &row);

    // Of a primary: the revision of the lists of its successors and of its machines; 0 before the
    // first change.
    qint64 successorsRevision() const;
    void setSuccessorsRevision(qint64 revision);

    // Of a secondary: its primary's machines, as it gave them last. Nothing before the first time.
    std::optional<SuccessorMachines> primaryMachines() const;
    // In place of those there are, in one transaction.
    void setPrimaryMachines(const SuccessorMachines &machines);
    void dropPrimaryMachines();
    // Its primary's machines with their places and whether each has moved, oldest first.
    QList<OldMachine> oldMachines() const;
    void setMoved(qint64 position, Time at);
    void forgetOldMachine(qint64 position);

private:
    Store &m_store;
};

} // namespace highraven
