#include "platform/core/Pace.h"

#include "platform/core/SystemChanges.h"

#include <QtEnvironmentVariables>

#include <algorithm>

namespace highraven
{

std::chrono::milliseconds paced(std::chrono::milliseconds pause)
{
    static const int times =
        maySetUpSystem() ? 1
                         : std::clamp(qEnvironmentVariableIntValue("HIGHRAVEN_TEST_PACE"), 1, 20);
    return pause / times;
}

} // namespace highraven
