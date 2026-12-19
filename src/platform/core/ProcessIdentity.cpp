#include "platform/core/ProcessIdentity.h"

namespace highraven
{

ProcessState stateOf(const ProcessIdentity &process)
{
    if (process.id <= 0 || process.started.isEmpty() || process.place != processPlace())
        return ProcessState::Unknown;
    const ProcessLook look = lookAtProcess(process.id);
    if (look.state != ProcessState::Running)
        return look.state;
    return look.started == process.started ? ProcessState::Running : ProcessState::Gone;
}

} // namespace highraven
