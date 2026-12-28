#pragma once

#include "protocol/Usage.h"

#include <QObject>

#include <chrono>
#include <functional>
#include <map>

namespace highraven
{

class Store;

// How much of each account's plan is used (docs/collector.md, "Account usage"): the newest reading
// of each account from each machine, and which of them counts. There is no history. The functions
// that change it throw a StoreError when the database fails, and then nothing has changed.
class AccountUsage : public QObject
{
    Q_OBJECT

public:
    using Clock = std::function<Time()>;

    // From then on a reading is deleted.
    static constexpr std::chrono::days kKeep{7};
    // Of one machine, far more than anybody has. Its oldest readings go first.
    static constexpr std::size_t kMostOfMachine = 50;

    AccountUsage(Store &store, Clock clock, QObject *parent = nullptr);

    // From the machine with that ID, and the name that it is paired under. One that is not newer
    // than the machine's last of that account changes nothing.
    void take(const QList<UsageReading> &readings, qint64 machine, const QString &machineName);
    // One for each account, by agent and account: the newest with limits while that is not old,
    // else the newest of all. So a computer that cannot ask does not hide what another one read.
    QList<UsageReading> current() const;
    // The machine was removed. MachineStore::remove() deletes what is stored of it.
    void forget(qint64 machine);
    // Deletes what is too old, and tells when time alone made another reading count.
    void tick();

signals:
    // current() gives something else.
    void changed();

private:
    struct Key {
        QString agent;
        QString accountId;
        qint64 machine = 0;
        auto operator<=>(const Key &) const = default;
    };

    void tellChange();
    // Those of `machine` that are too many with `news`.
    QList<Key> tooMany(const std::map<Key, UsageReading> &news, qint64 machine) const;

    Store &m_store;
    const Clock m_clock;
    std::map<Key, UsageReading> m_readings;
    QList<UsageReading> m_told; // what current() last gave to whoever listens
};

} // namespace highraven
