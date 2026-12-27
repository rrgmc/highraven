#pragma once

#include "protocol/MachineLoad.h"

#include <QList>
#include <QObject>

#include <functional>
#include <map>

namespace highraven
{

// How busy each computer is (docs/collector.md, "Computer load"): the newest reading of each, in
// memory alone. After a restart each computer tells again within a minute.
class MachineLoads : public QObject
{
    Q_OBJECT

public:
    using Clock = std::function<Time()>;

    explicit MachineLoads(Clock clock, QObject *parent = nullptr);

    // From the machine with that ID, and the name that it is paired under.
    void take(MachineLoad load, qint64 machine, const QString &machineName);
    // By name.
    QList<MachineLoad> current() const;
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
