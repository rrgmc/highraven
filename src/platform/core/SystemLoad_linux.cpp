#include "platform/core/SystemLoad.h"

#include <QFile>

namespace highraven
{

namespace
{

// The kernel writes it at each reading, and says that the file has no size.
QByteArray startOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) ? file.read(4096) : QByteArray();
}

} // namespace

std::optional<CpuTimes> readCpuTimes()
{
    return cpuTimesOfStat(startOf(QStringLiteral("/proc/stat")));
}

std::optional<MemoryUse> readMemoryUse()
{
    return memoryUseOfMeminfo(startOf(QStringLiteral("/proc/meminfo")));
}

} // namespace highraven
