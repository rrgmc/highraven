#pragma once

#include <QByteArray>

#include <optional>

namespace highraven
{

// How busy this computer is. A reading asks the system for a few counters: it starts no program and
// waits for nothing. What a reading gives and what it means are apart, so that every system tests
// the second.

// How long the cores worked since the computer started, all of them together, in a unit of the
// system's own.
struct CpuTimes {
    quint64 busy = 0;
    quint64 total = 0; // with the time in which they did nothing

    bool operator==(const CpuTimes &) const = default;
};

// In bytes.
struct MemoryUse {
    quint64 used = 0; // without what the system would give back at once, such as cached files
    quint64 total = 0;

    bool operator==(const MemoryUse &) const = default;
};

// Nothing when the system does not say.
std::optional<CpuTimes> readCpuTimes();
std::optional<MemoryUse> readMemoryUse();

// How much of the time between the two the cores worked, in percent. Nothing when no time went by,
// or when a counter went back, as one does that is full and starts at 0 again.
std::optional<int> cpuShare(const CpuTimes &before, const CpuTimes &now);
std::optional<int> memoryShare(const MemoryUse &memory);

// What the files of these names in Linux's /proc say. Nothing for one in another form.
std::optional<CpuTimes> cpuTimesOfStat(const QByteArray &stat);
std::optional<MemoryUse> memoryUseOfMeminfo(const QByteArray &meminfo);

} // namespace highraven
