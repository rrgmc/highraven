#include "collector/MachineStore.h"

#include "collector/Store.h"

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

Time timeOf(const QSqlQuery &query, int column)
{
    return timeFromText(query.value(column).toString());
}

} // namespace

QList<MachineStore::Row> MachineStore::load() const
{
    QList<Row> rows;
    QSqlQuery query = m_store.run(
        u"SELECT id, name, reporter_token, ui_token, local, paired_at, last_heard, removed_at,"
        " secondary, collector_token, revoked_collector_token FROM machines ORDER BY id"_s);
    while (query.next()) {
        rows.append({query.value(0).toLongLong(), query.value(1).toString(), hashAt(query, 2),
                     hashAt(query, 3), query.value(4).toBool(), timeOf(query, 5), timeOf(query, 6),
                     timeOf(query, 7), query.value(8).toString(), hashAt(query, 9),
                     hashAt(query, 10)});
    }
    return rows;
}

qint64 MachineStore::add(const Row &row)
{
    return m_store
        .run(u"INSERT INTO machines (name, reporter_token, ui_token, local, paired_at, last_heard,"
             " secondary, collector_token, revoked_collector_token)"
             " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
             {row.name, row.reporterToken.toString(), row.uiToken.toString(), row.isLocal,
              timeToText(row.pairedAt), timeToText(row.lastHeard), row.secondary,
              textOf(row.collectorToken), textOf(row.revokedCollectorToken)})
        .lastInsertId()
        .toLongLong();
}

void MachineStore::remove(qint64 id, Time now)
{
    m_store.run(u"UPDATE machines SET removed_at = ? WHERE id = ?"_s, {timeToText(now), id});
}

void MachineStore::setLastHeard(qint64 id, Time time)
{
    m_store.run(u"UPDATE machines SET last_heard = ? WHERE id = ?"_s, {timeToText(time), id});
}

void MachineStore::setSecondary(const Row &row)
{
    m_store.run(
        u"UPDATE machines SET secondary = ?, collector_token = ?,"
        " revoked_collector_token = ? WHERE id = ?"_s,
        {row.secondary, textOf(row.collectorToken), textOf(row.revokedCollectorToken), row.id});
}

} // namespace highraven
