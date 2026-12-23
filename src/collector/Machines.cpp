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

// As the list has it.
Machine shown(const MachineStore::Row &row)
{
    Machine machine;
    machine.id = row.id;
    machine.name = row.name;
    machine.isLocal = row.isLocal;
    machine.pairedAt = row.pairedAt;
    machine.lastHeard = row.lastHeard;
    machine.secondary = row.secondary;
    machine.isViewer = row.isViewer;
    return machine;
}

} // namespace

Machines::Machines(Store &store, Clock clock, QObject *parent)
    : QObject(parent), m_store(store), m_database(store), m_clock(std::move(clock))
{
    m_rows = m_store.load();
    for (const MachineStore::Row &row : std::as_const(m_rows))
        m_stored.insert(row.id, row.lastHeard);
    m_revision = m_store.successorsRevision();
    m_primaryMachines = m_store.primaryMachines();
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
            machines.append(shown(row));
            machines.last().isAsking = row.id == asking;
        }
    }
    return machines;
}

void Machines::add(const PairedMachine &machine)
{
    store(machine, [] {});
}

qint64 Machines::store(const PairedMachine &machine, const std::function<void()> &alsoNow)
{
    const Time now = m_clock();
    MachineStore::Row row{0,
                          machine.name,
                          machine.watcherToken,
                          machine.uiToken,
                          machine.isLocal,
                          now,
                          kNoTime,
                          kNoTime,
                          machine.collectorToken.isNull() ? QString() : kAllowed,
                          machine.collectorToken,
                          {},
                          std::nullopt,
                          machine.isViewer(),
                          machine.viewerToken};
    // Neither list has viewers.
    const qint64 revision = row.isViewer ? m_revision : nextRevision();
    QList<qint64> replaced;
    Store::Transaction transaction(m_database);
    if (machine.isLocal) {
        for (const MachineStore::Row &old : std::as_const(m_rows)) {
            // Paired once more over the network, it was made another computer's.
            if ((old.isLocal || old.uiToken.matches(machine.replacedToken)) &&
                !isSet(old.removedAt)) {
                m_store.remove(old.id, now);
                replaced.append(old.id);
            }
        }
    }
    row.id = m_store.add(row);
    if (revision != m_revision)
        m_store.setSuccessorsRevision(revision);
    alsoNow();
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
    setRevision(revision);
    return row.id;
}

QList<Machine> Machines::waiting() const
{
    QList<Machine> machines;
    if (!m_primaryMachines)
        return machines;
    for (const OldMachine &old : m_store.oldMachines()) {
        if (!isSet(old.movedAt)) {
            machines.append({old.position,
                             old.machine.name,
                             false,
                             false,
                             kNoTime,
                             kNoTime,
                             {},
                             m_primaryMachines->primary.name});
        }
    }
    return machines;
}

qint64 Machines::addMoved(const PairedMachine &machine, qint64 position)
{
    return store(machine, [&] { m_store.setMoved(position, m_clock()); });
}

void Machines::noteMoved(qint64 position)
{
    m_store.setMoved(position, m_clock());
    emit changed();
}

bool Machines::forgetWaiting(qint64 position)
{
    const QList<OldMachine> old = m_store.oldMachines();
    const bool isThere = std::ranges::any_of(old, [position](const OldMachine &one) {
        return one.position == position && !isSet(one.movedAt);
    });
    if (!isThere)
        return false;
    m_store.forgetOldMachine(position);
    m_primaryMachines = m_store.primaryMachines();
    emit changed();
    return true;
}

MachineStore::Row *Machines::find(qint64 id)
{
    const auto row = std::find_if(m_rows.begin(), m_rows.end(), [id](const auto &known) {
        return known.id == id && !isSet(known.removedAt);
    });
    return row == m_rows.end() ? nullptr : &*row;
}

MachineStore::Row *Machines::findMachine(qint64 id)
{
    MachineStore::Row *row = find(id);
    return row && !row->isViewer ? row : nullptr;
}

bool Machines::isViewer(qint64 id) const
{
    return std::ranges::any_of(m_rows, [id](const auto &row) {
        return row.id == id && row.isViewer && !isSet(row.removedAt);
    });
}

bool Machines::isLocal(qint64 id) const
{
    return std::ranges::any_of(m_rows, [id](const auto &row) {
        return row.id == id && row.isLocal && !isSet(row.removedAt);
    });
}

bool Machines::remove(qint64 id)
{
    MachineStore::Row *row = find(id);
    if (!row)
        return false;
    const Time now = m_clock();
    const qint64 revision = row->isViewer ? m_revision : nextRevision();
    Store::Transaction transaction(m_database);
    m_store.remove(id, now);
    if (revision != m_revision)
        m_store.setSuccessorsRevision(revision);
    transaction.commit();
    row->removedAt = now;
    renewAccess();
    emit changed();
    emit removed(id);
    setRevision(revision);
    return true;
}

std::optional<Machines::Secondary> Machines::askSecondary(qint64 id)
{
    MachineStore::Row *old = findMachine(id);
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
    MachineStore::Row *old = findMachine(id);
    if (!old)
        return std::nullopt;
    MachineStore::Row row = *old;
    const bool hadToken = !row.collectorToken.isNull();
    if (allow) {
        row.secondary = kAllowed;
    } else {
        row.secondary.clear();
        // It named its collector with the token that goes now.
        row.collector.reset();
        if (hadToken)
            row.revokedCollectorToken = std::exchange(row.collectorToken, TokenHash());
    }
    changeSecondary(*old, row);
    if (!allow && hadToken)
        emit secondaryRevoked(id);
    return shown(row);
}

bool Machines::nameCollector(qint64 id, const Successor &collector)
{
    MachineStore::Row *old = findMachine(id);
    if (!old)
        return false;
    MachineStore::Row row = *old;
    row.collector = collector;
    changeSecondary(*old, row);
    return true;
}

std::optional<Successor> Machines::collectorOf(qint64 id) const
{
    for (const MachineStore::Row &row : m_rows) {
        if (row.id == id && !isSet(row.removedAt) && row.secondary == kAllowed &&
            !row.collectorToken.isNull())
            return row.collector;
    }
    return std::nullopt;
}

Time Machines::pairedAt(qint64 id) const
{
    const auto row = std::ranges::find(m_rows, id, &MachineStore::Row::id);
    return row == m_rows.end() ? kNoTime : row->pairedAt;
}

bool Machines::hasLocal() const
{
    return std::ranges::any_of(
        m_rows, [](const auto &row) { return row.isLocal && !isSet(row.removedAt); });
}

bool Machines::hasViewer() const
{
    return std::ranges::any_of(
        m_rows, [](const auto &row) { return row.isViewer && !isSet(row.removedAt); });
}

void Machines::growRevision()
{
    const qint64 revision = nextRevision();
    m_store.setSuccessorsRevision(revision);
    setRevision(revision);
}

void Machines::changeSecondary(MachineStore::Row &old, const MachineStore::Row &row)
{
    const bool isSame =
        old.secondary == row.secondary && old.collectorToken == row.collectorToken &&
        old.revokedCollectorToken == row.revokedCollectorToken && old.collector == row.collector;
    if (isSame)
        return;
    // What the lists of successors and of machines say of it. A new token in place of another
    // changes neither: they hold no hash of it.
    const auto mayBe = [](const MachineStore::Row &one) { return one.secondary == kAllowed; };
    const bool changesLists = mayBe(old) != mayBe(row) ||
                              old.collectorToken.isNull() != row.collectorToken.isNull() ||
                              old.collector != row.collector;
    const qint64 revision = changesLists ? nextRevision() : m_revision;
    {
        // First, as it may throw.
        Store::Transaction transaction(m_database);
        m_store.setSecondary(row);
        if (changesLists)
            m_store.setSuccessorsRevision(revision);
        transaction.commit();
    }
    old = row;
    renewAccess();
    emit changed();
    setRevision(revision);
}

qint64 Machines::nextRevision() const
{
    return std::max<qint64>(m_clock().time_since_epoch().count(), m_revision + 1);
}

void Machines::setRevision(qint64 revision)
{
    if (revision == m_revision)
        return;
    m_revision = revision;
    emit successorsChanged();
}

Successors Machines::successors() const
{
    Successors successors{m_revision, {}};
    for (const MachineStore::Row &row : m_rows) {
        if (!isSet(row.removedAt) && row.secondary == kAllowed && !row.collectorToken.isNull() &&
            row.collector)
            successors.successors.append(*row.collector);
    }
    return successors;
}

SuccessorMachines Machines::successorMachines(const Successor &primary) const
{
    SuccessorMachines machines{m_revision, primary, {}};
    for (const MachineStore::Row &row : m_rows) {
        if (isSet(row.removedAt) || row.isViewer)
            continue;
        machines.machines.append({row.name, row.watcherToken, row.uiToken, row.isLocal,
                                  row.secondary == kAllowed, row.collector});
    }
    return machines;
}

bool Machines::keepPrimaryMachines(const SuccessorMachines &machines)
{
    // Only a greater revision of the same primary: a delayed answer, or a primary brought back from
    // a backup, never puts back a machine that was removed since.
    if (m_primaryMachines && m_primaryMachines->primary.id == machines.primary.id &&
        machines.revision <= m_primaryMachines->revision)
        return false;
    m_store.setPrimaryMachines(machines);
    m_primaryMachines = machines;
    return true;
}

void Machines::dropPrimaryMachines()
{
    if (!m_primaryMachines)
        return;
    m_store.dropPrimaryMachines();
    m_primaryMachines.reset();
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
        entries.append({row.id, row.watcherToken, row.uiToken, isSet(row.removedAt), row.isLocal,
                        row.collectorToken, row.revokedCollectorToken, row.viewerToken});
    m_access.setMachines(entries);
    m_access.setOwner(m_owner);
}

} // namespace highraven
