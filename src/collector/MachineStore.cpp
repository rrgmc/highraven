#include "collector/MachineStore.h"

#include "collector/Store.h"

#include <QJsonDocument>
#include <QSqlQuery>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

TokenHash hashAt(const QSqlQuery &query, int column)
{
    // One that is damaged matches no token.
    return TokenHash::fromString(query.value(column).toString()).value_or(TokenHash());
}

// Empty for none.
QString textOf(const TokenHash &hash)
{
    return hash.isNull() ? QString() : hash.toString();
}

// NULL for none, of which a UNIQUE column can hold many.
QVariant valueOf(const TokenHash &hash)
{
    return hash.isNull() ? QVariant() : QVariant(hash.toString());
}

// The values of `kind`.
const QString kMachine = u"machine"_s;
const QString kViewer = u"viewer"_s;

Time timeOf(const QSqlQuery &query, int column)
{
    return timeFromText(query.value(column).toString());
}

std::optional<Successor> collectorAt(const QSqlQuery &query, int column)
{
    const auto id = Fingerprint::fromString(query.value(column + 1).toString());
    if (!id)
        return std::nullopt;
    return Successor{query.value(column).toString(), *id};
}

QString nameOf(const std::optional<Successor> &collector)
{
    return collector ? collector->name : QString();
}

QString fingerprintOf(const std::optional<Successor> &collector)
{
    return collector ? collector->id.toString() : QString();
}

const QString kSuccessorsRevision = u"successors_revision"_s;
// Of a secondary.
const QString kPrimaryMachinesRevision = u"primary_machines_revision"_s;
const QString kPrimaryMachinesFrom = u"primary_machines_from"_s;

} // namespace

QList<MachineStore::Row> MachineStore::load() const
{
    QList<Row> rows;
    QSqlQuery query = m_store.run(
        u"SELECT id, name, reporter_token, ui_token, local, paired_at, last_heard, removed_at,"
        " secondary, collector_token, revoked_collector_token, collector_name,"
        " collector_fingerprint, kind, viewer_token FROM machines ORDER BY id"_s);
    while (query.next()) {
        rows.append({query.value(0).toLongLong(), query.value(1).toString(), hashAt(query, 2),
                     hashAt(query, 3), query.value(4).toBool(), timeOf(query, 5), timeOf(query, 6),
                     timeOf(query, 7), query.value(8).toString(), hashAt(query, 9),
                     hashAt(query, 10), collectorAt(query, 11),
                     query.value(13).toString() == kViewer, hashAt(query, 14)});
    }
    return rows;
}

qint64 MachineStore::add(const Row &row)
{
    return m_store
        .run(u"INSERT INTO machines (name, reporter_token, ui_token, local, paired_at, last_heard,"
             " secondary, collector_token, revoked_collector_token, collector_name,"
             " collector_fingerprint, kind, viewer_token)"
             " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
             {row.name, valueOf(row.watcherToken), valueOf(row.uiToken), row.isLocal,
              timeToText(row.pairedAt), timeToText(row.lastHeard), row.secondary,
              textOf(row.collectorToken), textOf(row.revokedCollectorToken), nameOf(row.collector),
              fingerprintOf(row.collector), row.isViewer ? kViewer : kMachine,
              valueOf(row.viewerToken)})
        .lastInsertId()
        .toLongLong();
}

void MachineStore::remove(qint64 id, Time now)
{
    m_store.run(u"UPDATE machines SET removed_at = ? WHERE id = ?"_s, {timeToText(now), id});
    m_store.run(u"DELETE FROM usage_readings WHERE machine = ?"_s, {id});
}

void MachineStore::setLastHeard(qint64 id, Time time)
{
    m_store.run(u"UPDATE machines SET last_heard = ? WHERE id = ?"_s, {timeToText(time), id});
}

void MachineStore::setSecondary(const Row &row)
{
    m_store.run(u"UPDATE machines SET secondary = ?, collector_token = ?,"
                " revoked_collector_token = ?, collector_name = ?, collector_fingerprint = ?"
                " WHERE id = ?"_s,
                {row.secondary, textOf(row.collectorToken), textOf(row.revokedCollectorToken),
                 nameOf(row.collector), fingerprintOf(row.collector), row.id});
}

qint64 MachineStore::successorsRevision() const
{
    return m_store.setting(kSuccessorsRevision).toLongLong();
}

void MachineStore::setSuccessorsRevision(qint64 revision)
{
    m_store.setSetting(kSuccessorsRevision, QString::number(revision));
}

std::optional<SuccessorMachines> MachineStore::primaryMachines() const
{
    const qint64 revision = m_store.setting(kPrimaryMachinesRevision).toLongLong();
    const auto from = Successor::fromJson(
        QJsonDocument::fromJson(m_store.setting(kPrimaryMachinesFrom).toUtf8()).object());
    if (revision <= 0 || !from)
        return std::nullopt;
    SuccessorMachines machines{revision, *from, {}};
    QSqlQuery query =
        m_store.run(u"SELECT name, reporter_token, ui_token, local, secondary, collector_name,"
                    " collector_fingerprint FROM primary_machines ORDER BY position"_s);
    while (query.next()) {
        machines.machines.append({query.value(0).toString(), hashAt(query, 1), hashAt(query, 2),
                                  query.value(3).toBool(), query.value(4).toBool(),
                                  collectorAt(query, 5)});
    }
    return machines;
}

void MachineStore::setPrimaryMachines(const SuccessorMachines &machines)
{
    Store::Transaction transaction(m_store);
    m_store.run(u"DELETE FROM primary_machines"_s);
    for (const SuccessorMachines::Machine &machine : machines.machines) {
        m_store.run(u"INSERT INTO primary_machines (name, reporter_token, ui_token, local,"
                    " secondary, collector_name, collector_fingerprint)"
                    " VALUES (?, ?, ?, ?, ?, ?, ?)"_s,
                    {machine.name, machine.watcherToken.toString(), machine.uiToken.toString(),
                     machine.isLocal, machine.mayBeSecondary, nameOf(machine.collector),
                     fingerprintOf(machine.collector)});
    }
    m_store.setSetting(kPrimaryMachinesRevision, QString::number(machines.revision));
    m_store.setSetting(
        kPrimaryMachinesFrom,
        QString::fromUtf8(QJsonDocument(machines.primary.toJson()).toJson(QJsonDocument::Compact)));
    transaction.commit();
}

QList<MachineStore::OldMachine> MachineStore::oldMachines() const
{
    QList<OldMachine> machines;
    QSqlQuery query =
        m_store.run(u"SELECT position, name, reporter_token, ui_token, local, secondary,"
                    " collector_name, collector_fingerprint, moved_at FROM primary_machines"
                    " ORDER BY position"_s);
    while (query.next()) {
        machines.append({query.value(0).toLongLong(),
                         {query.value(1).toString(), hashAt(query, 2), hashAt(query, 3),
                          query.value(4).toBool(), query.value(5).toBool(), collectorAt(query, 6)},
                         timeOf(query, 8)});
    }
    return machines;
}

void MachineStore::setMoved(qint64 position, Time at)
{
    m_store.run(u"UPDATE primary_machines SET moved_at = ? WHERE position = ?"_s,
                {timeToText(at), position});
}

void MachineStore::forgetOldMachine(qint64 position)
{
    m_store.run(u"DELETE FROM primary_machines WHERE position = ?"_s, {position});
}

void MachineStore::dropPrimaryMachines()
{
    Store::Transaction transaction(m_store);
    m_store.run(u"DELETE FROM primary_machines"_s);
    m_store.run(u"DELETE FROM settings WHERE name IN (?, ?)"_s,
                {kPrimaryMachinesRevision, kPrimaryMachinesFrom});
    transaction.commit();
}

} // namespace highraven
