#include "collector/Machines.h"

#include "collector/Store.h"

#include <QLoggingCategory>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

// How far the stored time may lag behind: it is only shown after a restart.
constexpr auto kStoreHeardEvery = 5min;

// The values of `secondary`.
const QString kAsked = QStringLiteral("asked");
const QString kAllowed = QStringLiteral("allowed");

} // namespace

Machines::Machines(Store &store, Clock clock, QObject *parent)
    : QObject(parent), m_store(store), m_database(store), m_clock(std::move(clock))
{
    m_rows = m_store.load();
    for (const MachineStore::Row &row : std::as_const(m_rows))
        m_stored.insert(row.id, row.lastHeard);
    renewAccess();
}

bool Machines::isEmpty() const
{
    return m_rows.isEmpty();
}

QList<Machine> Machines::list(qint64 asking) const
{
    QList<Machine> machines;
    for (const MachineStore::Row &row : m_rows) {
        if (!isSet(row.removedAt)) {
            machines.append({row.id, row.name, row.isLocal, row.id == asking, row.pairedAt,
                             row.lastHeard, row.secondary});
        }
    }
    return machines;
}

void Machines::add(const PairedMachine &machine)
{
    const Time now = m_clock();
    MachineStore::Row row{0,
                          machine.name,
                          machine.reporterToken,
                          machine.uiToken,
                          machine.isLocal,
                          now,
                          kNoTime,
                          kNoTime,
                          machine.collectorToken.isNull() ? QString() : kAllowed,
                          machine.collectorToken,
                          {}};
    QList<qint64> replaced;
    Store::Transaction transaction(m_database);
    if (machine.isLocal) {
        for (const MachineStore::Row &old : std::as_const(m_rows)) {
            if (old.isLocal && !isSet(old.removedAt)) {
                m_store.remove(old.id, now);
                replaced.append(old.id);
            }
        }
    }
    row.id = m_store.add(row);
    transaction.commit();

    for (MachineStore::Row &old : m_rows) {
        if (replaced.contains(old.id))
            old.removedAt = now;
    }
    m_rows.append(row);
    renewAccess();
    emit changed();
    for (const qint64 id : std::as_const(replaced))
        emit removed(id);
}

MachineStore::Row *Machines::find(qint64 id)
{
    const auto row = std::find_if(m_rows.begin(), m_rows.end(), [id](const auto &known) {
        return known.id == id && !isSet(known.removedAt);
    });
    return row == m_rows.end() ? nullptr : &*row;
}

bool Machines::remove(qint64 id)
{
    MachineStore::Row *row = find(id);
    if (!row)
        return false;
    const Time now = m_clock();
    m_store.remove(id, now);
    row->removedAt = now;
    renewAccess();
    emit changed();
    emit removed(id);
    return true;
}

std::optional<Machines::Secondary> Machines::askSecondary(qint64 id)
{
    MachineStore::Row *old = find(id);
    if (!old)
        return std::nullopt;
    MachineStore::Row row = *old;
    Secondary answer;
    const bool replaces = row.secondary == kAllowed && !row.collectorToken.isNull();
    if (row.secondary == kAllowed) {
        answer = {true, newToken(TokenKind::Collector)};
        row.collectorToken = TokenHash::of(answer.token);
    } else {
        row.secondary = kAsked;
    }
    changeSecondary(*old, row);
    // The streams that are open now are the old token's: it has no channel left.
    if (replaces)
        emit secondaryRevoked(id);
    return answer;
}

std::optional<Machine> Machines::allowSecondary(qint64 id, bool allow)
{
    MachineStore::Row *old = find(id);
    if (!old)
        return std::nullopt;
    MachineStore::Row row = *old;
    const bool hadToken = !row.collectorToken.isNull();
    if (allow) {
        row.secondary = kAllowed;
    } else {
        row.secondary.clear();
        if (hadToken)
            row.revokedCollectorToken = std::exchange(row.collectorToken, TokenHash());
    }
    changeSecondary(*old, row);
    if (!allow && hadToken)
        emit secondaryRevoked(id);
    return Machine{row.id,       row.name,      row.isLocal,  false,
                   row.pairedAt, row.lastHeard, row.secondary};
}

void Machines::changeSecondary(MachineStore::Row &old, const MachineStore::Row &row)
{
    const bool isSame = old.secondary == row.secondary &&
                        old.collectorToken == row.collectorToken &&
                        old.revokedCollectorToken == row.revokedCollectorToken;
    if (isSame)
        return;
    m_store.setSecondary(row); // first, as it may throw
    old = row;
    renewAccess();
    emit changed();
}

void Machines::setOwner(const TokenHash &token)
{
    m_owner = token;
    renewAccess();
}

Access Machines::accessOf(const QByteArray &authorization, bool isFromHere)
{
    const Access access = m_access.accessOf(authorization, isFromHere);
    if (access.machine == 0 || access.wasRemoved)
        return access;
    const auto row = std::find_if(m_rows.begin(), m_rows.end(), [&access](const auto &known) {
        return known.id == access.machine;
    });
    if (row == m_rows.end())
        return access;
    row->lastHeard = m_clock();
    if (row->lastHeard - m_stored.value(row->id) >= kStoreHeardEvery) {
        m_stored.insert(row->id, row->lastHeard);
        try {
            m_store.setLastHeard(row->id, row->lastHeard);
        } catch (const StoreError &error) {
            // No reason to refuse the machine.
            qWarning("cannot note when a machine was heard from: %s", qPrintable(error.message()));
        }
    }
    return access;
}

void Machines::renewAccess()
{
    QList<AccessList::Entry> entries;
    for (const MachineStore::Row &row : std::as_const(m_rows))
        entries.append({row.id, row.reporterToken, row.uiToken, isSet(row.removedAt), row.isLocal,
                        row.collectorToken, row.revokedCollectorToken});
    m_access.setMachines(entries);
    m_access.setOwner(m_owner);
}

} // namespace highraven
