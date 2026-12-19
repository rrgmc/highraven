#include "platform/core/ProcessTree.h"

#include <windows.h>

#include <cstddef>
#include <vector>

namespace highraven
{

struct ProcessTree::Private {
    HANDLE job = nullptr;
    std::vector<std::byte> attributes;
    STARTUPINFOEXW startup = {};

    LPPROC_THREAD_ATTRIBUTE_LIST list()
    {
        return reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
    }
};

ProcessTree::ProcessTree(QProcess &process) : d(new Private)
{
    d->job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(d->job, JobObjectExtendedLimitInformation, &limits, sizeof limits);

    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    d->attributes.resize(size);
    InitializeProcThreadAttributeList(d->list(), 1, 0, &size);
    // In the job from its first instruction, so that nothing it starts is missed.
    UpdateProcThreadAttribute(d->list(), 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &d->job, sizeof d->job,
                              nullptr, nullptr);

    process.setCreateProcessArgumentsModifier([this](QProcess::CreateProcessArguments *arguments) {
        arguments->flags |= CREATE_NO_WINDOW;
        if (arguments->flags & EXTENDED_STARTUPINFO_PRESENT) {
            qWarning("QProcess fills in attributes of its own: the child is in no job");
            return;
        }
        d->startup.StartupInfo = *arguments->startupInfo;
        d->startup.StartupInfo.cb = sizeof d->startup;
        d->startup.lpAttributeList = d->list();
        arguments->startupInfo = &d->startup.StartupInfo;
        arguments->flags |= EXTENDED_STARTUPINFO_PRESENT;
    });
}

ProcessTree::~ProcessTree()
{
    DeleteProcThreadAttributeList(d->list());
    CloseHandle(d->job); // ends its members
}

void ProcessTree::end()
{
    TerminateJobObject(d->job, 1);
}

void ProcessTree::setRawArguments(QProcess &process, const QString &arguments)
{
    process.setNativeArguments(arguments);
}

} // namespace highraven
