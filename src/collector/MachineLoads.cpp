#include "collector/MachineLoads.h"

#include <algorithm>
#include <utility>

namespace highraven
{

MachineLoads::MachineLoads(Clock clock, QObject *parent)
    : QObject(parent), m_clock(std::move(clock))
{
}

void MachineLoads::take(MachineLoad load, qint64 machine, const QString &machineName)
{
    load.machine = machineName;
    load.takenAt = m_clock();
    // A computer that was paired once more has another ID, and says nothing under the one before.
    std::erase_if(m_loads, [&](const auto &entry) {
        return entry.first != machine && entry.second.machine == machineName &&
               entry.second.isOldAt(load.takenAt);
    });
    m_loads.insert_or_assign(machine, std::move(load));
    emit changed();
}

QList<MachineLoad> MachineLoads::current() const
{
    QList<MachineLoad> loads;
    for (const auto &[machine, load] : m_loads)
        loads.append(load);
    std::ranges::stable_sort(loads, [](const MachineLoad &a, const MachineLoad &b) {
        return a.machine.compare(b.machine, Qt::CaseInsensitive) < 0;
    });
    return loads;
}

void MachineLoads::forget(qint64 machine)
{
    if (m_loads.erase(machine) > 0)
        emit changed();
}

} // namespace highraven
