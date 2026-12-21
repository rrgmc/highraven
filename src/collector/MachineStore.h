#pragma once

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
        TokenHash reporterToken;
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
    };

    explicit MachineStore(Store &store) : m_store(store) {}

    // With the removed ones, oldest first.
    QList<Row> load() const;
    // Gives its ID.
    qint64 add(const Row &row);
    // Keeps the row, so that the machine can be told, and its ID is never used again.
    void remove(qint64 id, Time now);
    void setLastHeard(qint64 id, Time time);
    // Its `secondary` and the hashes of its collector's token.
    void setSecondary(const Row &row);

private:
    Store &m_store;
};

} // namespace highraven
