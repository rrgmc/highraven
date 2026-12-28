#include "collector/AccountUsage.h"

#include "collector/ClockAhead.h"
#include "collector/Store.h"

#include <QJsonDocument>
#include <QSqlQuery>

#include <algorithm>
#include <utility>
#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Whether `reading` counts rather than `other`, of the same account.
bool countsBefore(const UsageReading &reading, const UsageReading &other, Time now)
{
    const auto rank = [now](const UsageReading &one) {
        const bool isFresh = one.trouble == UsageReading::Trouble::None && !one.isOldAt(now);
        return std::pair(isFresh, one.takenAt);
    };
    return rank(reading) > rank(other);
}

} // namespace

AccountUsage::AccountUsage(Store &store, Clock clock, QObject *parent)
    : QObject(parent), m_store(store), m_clock(std::move(clock))
{
    QSqlQuery query =
        m_store.run(u"SELECT agent, account_id, machine, payload FROM usage_readings"_s);
    while (query.next()) {
        m_readings.insert_or_assign(
            Key{query.value(0).toString(), query.value(1).toString(), query.value(2).toLongLong()},
            UsageReading::fromJson(
                QJsonDocument::fromJson(query.value(3).toString().toUtf8()).object()));
    }
    m_told = current();
}

void AccountUsage::take(const QList<UsageReading> &readings, qint64 machine,
                        const QString &machineName)
{
    const Time now = m_clock();
    std::map<Key, UsageReading> news;
    for (UsageReading reading : readings) {
        reading.machine = machineName;
        if (reading.takenAt > now + kClockAhead)
            reading.takenAt = now;
        const Key key{reading.agent, reading.accountId, machine};
        const auto isNewer = [&](const std::map<Key, UsageReading> &there) {
            const auto it = there.find(key);
            return it == there.end() || it->second.takenAt < reading.takenAt;
        };
        if (reading.takenAt >= now - kKeep && isNewer(m_readings) && isNewer(news))
            news.insert_or_assign(key, std::move(reading));
    }
    if (news.empty())
        return;
    const QList<Key> gone = tooMany(news, machine);
    Store::Transaction transaction(m_store);
    for (const auto &[key, reading] : news) {
        m_store.run(
            u"INSERT INTO usage_readings (agent, account_id, machine, taken_at, payload)"
            " VALUES (?, ?, ?, ?, ?) ON CONFLICT(agent, account_id, machine) DO UPDATE SET"
            " taken_at = excluded.taken_at, payload = excluded.payload"_s,
            {key.agent, key.accountId, key.machine, timeToText(reading.takenAt),
             QString::fromUtf8(QJsonDocument(reading.toJson()).toJson(QJsonDocument::Compact))});
    }
    for (const Key &key : gone) {
        m_store.run(
            u"DELETE FROM usage_readings WHERE agent = ? AND account_id = ? AND machine = ?"_s,
            {key.agent, key.accountId, key.machine});
    }
    transaction.commit();
    for (auto &[key, reading] : news)
        m_readings.insert_or_assign(key, std::move(reading));
    for (const Key &key : gone)
        m_readings.erase(key);
    tellChange();
}

QList<AccountUsage::Key> AccountUsage::tooMany(const std::map<Key, UsageReading> &news,
                                               qint64 machine) const
{
    std::vector<std::pair<Time, Key>> all;
    for (const auto &[key, reading] : news)
        all.emplace_back(reading.takenAt, key);
    for (const auto &[key, reading] : m_readings) {
        if (key.machine == machine && !news.contains(key))
            all.emplace_back(reading.takenAt, key);
    }
    if (all.size() <= kMostOfMachine)
        return {};
    std::ranges::sort(all);
    QList<Key> oldest;
    for (std::size_t i = 0; i < all.size() - kMostOfMachine; ++i)
        oldest.append(all[i].second);
    return oldest;
}

QList<UsageReading> AccountUsage::current() const
{
    const Time now = m_clock();
    QList<UsageReading> chosen;
    for (const auto &[key, reading] : m_readings) { // those of one account follow each other
        if (chosen.isEmpty() || chosen.last().agent != key.agent ||
            chosen.last().accountId != key.accountId)
            chosen.append(reading);
        else if (countsBefore(reading, chosen.last(), now))
            chosen.last() = reading;
    }
    return chosen;
}

void AccountUsage::forget(qint64 machine)
{
    std::erase_if(m_readings,
                  [machine](const auto &entry) { return entry.first.machine == machine; });
    tellChange();
}

void AccountUsage::tick()
{
    const Time cut = m_clock() - kKeep;
    const auto isGone = [cut](const auto &entry) { return entry.second.takenAt < cut; };
    if (std::ranges::any_of(m_readings, isGone)) {
        m_store.run(u"DELETE FROM usage_readings WHERE taken_at < ?"_s, {timeToText(cut)});
        std::erase_if(m_readings, isGone);
    }
    tellChange();
}

void AccountUsage::tellChange()
{
    QList<UsageReading> now = current();
    if (now == m_told)
        return;
    m_told = std::move(now);
    emit changed();
}

} // namespace highraven
