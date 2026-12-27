#include "platform/core/SystemLoad.h"

#include <mach/mach.h>
#include <mach/vm_page_size.h>
#include <sys/sysctl.h>

namespace highraven
{

namespace
{

// Every call of mach_host_self() takes another reference to it, so one is kept.
host_t host()
{
    static const host_t port = mach_host_self();
    return port;
}

} // namespace

std::optional<CpuTimes> readCpuTimes()
{
    host_cpu_load_info_data_t info = {};
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    if (host_statistics(host(), HOST_CPU_LOAD_INFO, reinterpret_cast<host_info_t>(&info), &count) !=
        KERN_SUCCESS)
        return std::nullopt;
    const quint64 busy = quint64(info.cpu_ticks[CPU_STATE_USER]) +
                         info.cpu_ticks[CPU_STATE_SYSTEM] + info.cpu_ticks[CPU_STATE_NICE];
    return CpuTimes{busy, busy + info.cpu_ticks[CPU_STATE_IDLE]};
}

std::optional<MemoryUse> readMemoryUse()
{
    quint64 total = 0;
    size_t size = sizeof total;
    if (::sysctlbyname("hw.memsize", &total, &size, nullptr, 0) != 0 || total == 0)
        return std::nullopt;
    vm_statistics64_data_t info = {};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(host(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&info), &count) !=
        KERN_SUCCESS)
        return std::nullopt;
    // Activity Monitor's "Memory Used": the memory of apps, without what they said can go, what is
    // wired, and what the compressor holds.
    const quint64 apps = info.internal_page_count > info.purgeable_count
                             ? info.internal_page_count - info.purgeable_count
                             : 0;
    const quint64 pages = apps + info.wire_count + info.compressor_page_count;
    return MemoryUse{pages * vm_kernel_page_size, total};
}

} // namespace highraven
