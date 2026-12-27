#include "platform/core/SystemLoad.h"

#include <QList>

#include <algorithm>
#include <cmath>

namespace highraven
{

namespace
{

std::optional<int> percent(quint64 part, quint64 whole)
{
    if (whole == 0)
        return std::nullopt;
    const double share = 100.0 * static_cast<double>(part) / static_cast<double>(whole);
    return std::clamp(static_cast<int>(std::lround(share)), 0, 100);
}

// Of a line such as "MemTotal:       16303428 kB", in bytes. The unit is always this one.
std::optional<quint64> amountOf(const QByteArray &meminfo, const QByteArray &name)
{
    const QList<QByteArray> lines = meminfo.split('\n');
    for (const QByteArray &line : lines) {
        if (!line.startsWith(name + ':'))
            continue;
        const QList<QByteArray> words = line.sliced(name.size() + 1).simplified().split(' ');
        bool isNumber = false;
        const quint64 amount = words.first().toULongLong(&isNumber);
        return isNumber ? std::optional(amount * 1024) : std::nullopt;
    }
    return std::nullopt;
}

} // namespace

std::optional<int> cpuShare(const CpuTimes &before, const CpuTimes &now)
{
    if (now.total <= before.total || now.busy < before.busy)
        return std::nullopt;
    return percent(now.busy - before.busy, now.total - before.total);
}

std::optional<int> memoryShare(const MemoryUse &memory)
{
    return percent(memory.used, memory.total);
}

std::optional<CpuTimes> cpuTimesOfStat(const QByteArray &stat)
{
    // The first line is of all cores: "cpu  user nice system idle iowait irq softirq steal guest
    // guest_nice". The last two are in the first two already.
    const QList<QByteArray> words =
        stat.first(std::max<qsizetype>(0, stat.indexOf('\n'))).simplified().split(' ');
    constexpr qsizetype idle = 4;
    constexpr qsizetype waiting = 5; // for a disk: nothing works meanwhile
    constexpr qsizetype last = 8;
    if (words.first() != "cpu" || words.size() <= idle)
        return std::nullopt;
    CpuTimes times;
    for (qsizetype i = 1; i <= std::min(last, words.size() - 1); ++i) {
        bool isNumber = false;
        const quint64 time = words.at(i).toULongLong(&isNumber);
        if (!isNumber)
            return std::nullopt;
        times.total += time;
        if (i != idle && i != waiting)
            times.busy += time;
    }
    return times;
}

std::optional<MemoryUse> memoryUseOfMeminfo(const QByteArray &meminfo)
{
    const auto total = amountOf(meminfo, "MemTotal");
    const auto available = amountOf(meminfo, "MemAvailable");
    if (!total || !available || *total == 0 || *available > *total)
        return std::nullopt;
    return MemoryUse{*total - *available, *total};
}

} // namespace highraven
