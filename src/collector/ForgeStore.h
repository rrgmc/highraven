#pragma once

#include "collector/ForgeTables.h"

#include <QSet>
#include <QString>

namespace highraven
{

class Store;

// The tables of the collector's database for what GitHub and GitLab said. Every function throws a
// StoreError when the database fails.
class ForgeStore
{
public:
    explicit ForgeStore(Store &store) : m_store(store) {}

    ForgeTables load() const;
    // Writes the rows of `changed`, in place of those that are there.
    void save(const ForgeTables &changed, Time now);

    // Notes that a session was told about `subject`. False when it was before.
    bool remember(const QString &sessionId, const QString &kind, const QString &subject, Time now);

    // The digests of the entries that another computer than the collector's own added
    // (ForgeEntry::isByOther).
    QSet<QString> byOthers() const;
    void setByOthers(const QSet<QString> &digests);

    // Deletes what nobody asked about since `before`.
    void prune(Time before);

private:
    Store &m_store;
};

} // namespace highraven
