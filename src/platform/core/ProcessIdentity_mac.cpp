#include "platform/core/ProcessIdentity.h"

#include <cerrno>
#include <csignal>

#include <libproc.h>
#include <sys/proc.h>

namespace highraven
{

QString processPlace()
{
    return {};
}

ProcessLook lookAtProcess(qint64 id)
{
    const pid_t process = static_cast<pid_t>(id);
    proc_bsdinfo info = {};
    // With 1 it also finds one whose parent has not asked yet how it ended.
    if (proc_pidinfo(process, PROC_PIDTBSDINFO, 1, &info, sizeof info) !=
        static_cast<int>(sizeof info)) {
        const bool isGone = ::kill(process, 0) != 0 && errno == ESRCH;
        return {isGone ? ProcessState::Gone : ProcessState::Unknown};
    }
    if (info.pbi_status == SZOMB)
        return {ProcessState::Gone};
    const quint64 start = info.pbi_start_tvsec * 1000000 + info.pbi_start_tvusec;
    return {ProcessState::Running, QString::number(start)};
}

} // namespace highraven
