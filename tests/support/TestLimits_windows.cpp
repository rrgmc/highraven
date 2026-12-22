#include "support/TestLimits.h"

#include <windows.h>

#include <thread>

namespace highraven::testing::held
{

// The handle keeps the id from going to another process.
quintptr hold(qint64 processId)
{
    return reinterpret_cast<quintptr>(
        OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, static_cast<DWORD>(processId)));
}

void end(quintptr process)
{
    if (process)
        TerminateProcess(reinterpret_cast<HANDLE>(process), 1);
}

void release(quintptr process)
{
    if (process)
        CloseHandle(reinterpret_cast<HANDLE>(process));
}

} // namespace highraven::testing::held

void highraven::testing::startWatch(void (*watch)())
{
    std::thread(watch).detach();
}
