#include "paired/CollectorRanking.h"

#include <algorithm>

namespace highraven
{

void CollectorRanking::setOrder(const QList<Fingerprint> &order, Time now)
{
    QList<Entry> entries;
    QList<Fingerprint> before;
    for (const Entry &entry : std::as_const(m_entries))
        before.append(entry.id);
    if (order == before)
        return;
    for (const Fingerprint &id : order) {
        const Entry *known = find(id);
        entries.append(known ? *known : Entry{id, State::Unknown, now});
    }
    m_entries = entries;
    if (m_chosen && !find(*m_chosen))
        m_chosen.reset();
    if (!find(m_current))
        m_current = {};
    m_pickNow = true;
    m_pickSince = now;
}

void CollectorRanking::noteAnswer(const Fingerprint &id, Time now)
{
    if (Entry *entry = find(id); entry && entry->state != State::Answering) {
        entry->state = State::Answering;
        entry->since = now;
    }
}

void CollectorRanking::noteSilence(const Fingerprint &id, Time now)
{
    if (Entry *entry = find(id); entry && entry->state != State::Silent) {
        entry->state = State::Silent;
        entry->since = now;
    }
}

void CollectorRanking::choose(const Fingerprint &id)
{
    if (find(id))
        m_chosen = id;
}

void CollectorRanking::chooseAutomatically(Time now)
{
    if (!m_chosen)
        return;
    m_chosen.reset();
    m_pickNow = true;
    m_pickSince = now;
}

Fingerprint CollectorRanking::current(Time now)
{
    if (m_chosen) {
        m_current = *m_chosen;
        return m_current;
    }
    // The best that answers, as far as it can be said.
    const auto best = std::ranges::find(m_entries, State::Answering, &Entry::state);
    const bool isWaiting = now - m_pickSince < kFirstWait &&
                           std::any_of(
                               m_entries.begin(), best,
                               [](const Entry &entry) { return entry.state == State::Unknown; });
    const Entry *followed = find(m_current);
    if (m_pickNow) {
        if (isWaiting)
            return m_current;
        if (best != m_entries.end()) {
            m_current = best->id;
            m_pickNow = false;
        }
    } else if (!followed || followed->state != State::Answering) {
        if (best != m_entries.end())
            m_current = best->id;
    } else {
        for (const Entry &entry : std::as_const(m_entries)) {
            if (entry.id == m_current)
                break;
            if (entry.state == State::Answering && now - entry.since >= kSteady) {
                m_current = entry.id;
                break;
            }
        }
    }
    if (m_current.isNull() && !m_entries.isEmpty())
        m_current = m_entries.first().id;
    return m_current;
}

bool CollectorRanking::isAnswering(const Fingerprint &id) const
{
    const Entry *entry = find(id);
    return entry && entry->state == State::Answering;
}

std::optional<CollectorRanking::Time> CollectorRanking::nextLook() const
{
    if (m_chosen)
        return std::nullopt;
    std::optional<Time> next;
    if (m_pickNow && std::ranges::find(m_entries, State::Unknown, &Entry::state) != m_entries.end())
        next = m_pickSince + kFirstWait;
    for (const Entry &entry : m_entries) {
        if (entry.id == m_current)
            break;
        if (entry.state == State::Answering) {
            const Time steady = entry.since + kSteady;
            next = next ? std::min(*next, steady) : steady;
        }
    }
    return next;
}

CollectorRanking::Entry *CollectorRanking::find(const Fingerprint &id)
{
    const auto it = std::ranges::find(m_entries, id, &Entry::id);
    return it == m_entries.end() ? nullptr : &*it;
}

const CollectorRanking::Entry *CollectorRanking::find(const Fingerprint &id) const
{
    const auto it = std::ranges::find(m_entries, id, &Entry::id);
    return it == m_entries.end() ? nullptr : &*it;
}

} // namespace highraven
