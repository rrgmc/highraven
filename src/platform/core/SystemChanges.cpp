#include "platform/core/SystemChanges.h"

#include "platform/core/AppPaths.h"

namespace highraven
{

bool maySetUpSystem(const AppPaths &paths)
{
    return !paths.isTest() && !qEnvironmentVariableIsSet("HIGHRAVEN_NO_SYSTEM");
}

} // namespace highraven
