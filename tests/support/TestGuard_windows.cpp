#include "support/TestGuard.h"

#include <windows.h>

namespace highraven::testing
{

namespace
{

// Never closed by hand: the system closes them with this process, however it ends, and no other
// one inherits them.
HANDLE testJob = nullptr;  // this process, and all that it starts
HANDLE otherJob = nullptr; // those of guardProgram()

bool setLimits(HANDLE job, DWORD flags)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = flags;
    return SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits,
                                   sizeof limits) != 0;
}

HANDLE endingJob()
{
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job && !setLimits(job, JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)) {
        CloseHandle(job);
        return nullptr;
    }
    return job;
}

} // namespace

bool guard::start()
{
    otherJob = endingJob();
    testJob = endingJob();
    return testJob && AssignProcessToJobObject(testJob, GetCurrentProcess());
}

// Or the end of this process, which is in the job itself, would end the others.
void guard::release()
{
    for (const HANDLE job : {testJob, otherJob}) {
        if (job)
            setLimits(job, 0);
    }
}

void guardProgram(qint64 processId)
{
    if (!otherJob)
        return;
    const HANDLE process =
        OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION,
                    FALSE, static_cast<DWORD>(processId));
    if (!process)
        return;
    BOOL isInTestJob = FALSE;
    if (IsProcessInJob(process, testJob, &isInTestJob) && !isInTestJob)
        AssignProcessToJobObject(otherJob, process);
    CloseHandle(process);
}

} // namespace highraven::testing
