#pragma once

#include "paired/Successors.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>

namespace highraven
{

class Machines;
class PinnedReply;
class PrimaryConnection;
struct PinnedAnswer;

// A secondary prepares to take its primary's place (docs/protocol.md, "Moving to a new primary"):
// as each stream to the primary opens, it names its collector's key with
// PUT /machines/this/collector, and then asks for the primary's machines with
// GET /successors/machines, and again at each "successors" on the stream. It keeps them, of a
// greater revision only, and accepts nobody by them while it is a secondary. Taken back or
// removed, it deletes them.
class MachinesCopy : public QObject
{
    Q_OBJECT

public:
    // All of them must outlive this. `own` is this collector, `primary` the one it copies from, by
    // its key, and `name` what that one is called.
    MachinesCopy(PrimaryConnection &connection, Machines &machines, const Successor &own,
                 const Fingerprint &primary, const QString &name, QObject *parent = nullptr);
    ~MachinesCopy() override;

    // For the collector's status: the revision of the list it keeps, and how many machines it has.
    QJsonObject status() const;

private:
    void opened();
    void connectionChanged();
    // Names the collector first when it must, then asks for the list.
    void next();
    void named(const PinnedAnswer &answer);
    void heard(const PinnedAnswer &answer);
    // Logs each trouble once, until another one or none.
    void note(const QString &trouble);
    void drop();

    PrimaryConnection &m_connection;
    Machines &m_machines;
    const Successor m_own;
    const Fingerprint m_primary;
    const QString m_name;
    QPointer<PinnedReply> m_reply;
    bool m_mustName = false;
    bool m_mustAsk = false;
    QString m_trouble;
};

} // namespace highraven
