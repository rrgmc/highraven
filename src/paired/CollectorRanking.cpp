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
    if (m_standIn && (!find(*m_standIn) || m_entries.first().id == *m_standIn))
        m_standIn.reset();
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

void CollectorRanking::forgetAnswers(Time now)
{
    for (Entry &entry : m_entries) {
        entry.state = State::Unknown;
        entry.since = now;
    }
    m_pickNow = true;
    m_pickSince = now;
}

void CollectorRanking::setStandIn(const std::optional<Fingerprint> &id, Time now)
{
    const bool isOne = id && find(*id) && m_entries.first().id != *id;
    const std::optional<Fingerprint> standIn = isOne ? id : std::nullopt;
    if (standIn == m_standIn)
        return;
    m_standIn = standIn;
    m_standInSince = now;
    m_pickNow = true;
    m_pickSince = now;
}

bool CollectorRanking::isStandInOver(Time now) const
{
    if (!m_standIn || m_chosen)
        return false;
    const Entry &main = m_entries.first();
    return main.state == State::Answering && m_current == main.id &&
           now - std::max(main.since, m_standInSince) >= kSteady;
}

std::optional<Fingerprint> CollectorRanking::offered(Time now) const
{
    if (m_chosen || m_entries.isEmpty())
        return std::nullopt;
    const Entry &main = m_entries.first();
    if (main.state != State::Silent || now - main.since < kOfferAfter)
        return std::nullopt;
    if (m_standIn && isAnswering(*m_standIn))
        return std::nullopt;
    const auto best = std::ranges::find(m_entries, State::Answering, &Entry::state);
    return best == m_entries.end() ? std::nullopt : std::optional(best->id);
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
    if (m_entries.isEmpty()) {
        m_current = {};
        return m_current;
    }
    const QList<Entry> candidates = this->candidates();
    const auto followed = std::ranges::find(candidates, m_current, &Entry::id);
    if (followed == candidates.end())
        m_current = {};
    // The best that answers, as far as it can be said.
    const auto best = std::ranges::find(candidates, State::Answering, &Entry::state);
    if (m_pickNow) {
        // For the main one, which may only have been asked just now.
        const bool isEarly =
            candidates.first().state == State::Unknown && now - m_pickSince < kFirstWait;
        if (best != candidates.end() && !isEarly) {
            m_current = best->id;
            m_pickNow = false;
        }
    } else if (followed == candidates.end() || followed->state != State::Answering) {
        if (best != candidates.end())
            m_current = best->id;
    } else if (const Entry &main = candidates.first();
               main.state == State::Answering && now - main.since >= kSteady) {
        m_current = main.id;
    }
    if (m_current.isNull())
        m_current = candidates.first().id;
    return m_current;
}

bool CollectorRanking::isSilent(const Fingerprint &id, Time now) const
{
    const Entry *entry = find(id);
    return entry && entry->state == State::Silent && now - entry->since >= kOfferAfter;
}

bool CollectorRanking::isAnswering(const Fingerprint &id) const
{
    const Entry *entry = find(id);
    return entry && entry->state == State::Answering;
}

std::optional<CollectorRanking::Time> CollectorRanking::nextLook(Time now) const
{
    if (m_chosen || m_entries.isEmpty())
        return std::nullopt;
    const Entry &main = m_entries.first();
    Time next = m_pickSince + kFirstWait;
    if (main.state == State::Answering)
        next = (m_standIn ? std::max(main.since, m_standInSince) : main.since) + kSteady;
    else if (main.state == State::Silent)
        next = main.since + kOfferAfter;
    return next > now ? std::optional(next) : std::nullopt;
}

QList<CollectorRanking::Entry> CollectorRanking::candidates() const
{
    QList<Entry> candidates;
    for (const Entry &entry : m_entries) {
        if (candidates.isEmpty() || entry.id == m_standIn)
            candidates.append(entry);
    }
    return candidates;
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
