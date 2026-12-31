#pragma once

#include "protocol/MachineLoad.h"

#include <QList>
#include <QObject>

#include <functional>
#include <map>

namespace highraven
{

// How busy each computer is (docs/collector.md, "Computer load"): the newest reading of each and
// those of the hour before it, in memory alone. After a restart each computer tells again within a
// minute, and the hour begins anew.
class MachineLoads : public QObject
{
    Q_OBJECT

public:
    using Clock = std::function<Time()>;

    explicit MachineLoads(Clock clock, QObject *parent = nullptr);

    // From the machine with that ID, and the name that it is paired under.
    void take(MachineLoad load, qint64 machine, const QString &machineName);
    // By name, without their history.
    QList<MachineLoad> current() const;
    // The same with it.
    QList<MachineLoad> withHistory() const;
    // The machine was removed.
    void forget(qint64 machine);

signals:
    // current() gives something else.
    void changed();

private:
    const Clock m_clock;
    std::map<qint64, MachineLoad> m_loads;
};

} // namespace highraven
