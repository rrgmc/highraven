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
    QList<LoadReading> before;
    if (const auto known = m_loads.find(machine); known != m_loads.end())
        before = std::move(known->second.history);
    // A computer that was paired once more has another ID, and says nothing under the one before.
    std::erase_if(m_loads, [&](const auto &entry) {
        const bool isGone = entry.first != machine && entry.second.machine == machineName &&
                            entry.second.isOldAt(load.takenAt);
        if (isGone && before.isEmpty())
            before = entry.second.history;
        return isGone;
    });
    load.addToHistory(std::move(before));
    m_loads.insert_or_assign(machine, std::move(load));
    emit changed();
}

QList<MachineLoad> MachineLoads::current() const
{
    QList<MachineLoad> loads = withHistory();
    for (MachineLoad &load : loads)
        load.history.clear();
    return loads;
}

QList<MachineLoad> MachineLoads::withHistory() const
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
