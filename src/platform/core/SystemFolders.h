#pragma once

#include <QString>

namespace highraven
{

// The user's home folder: USERPROFILE on Windows and HOME elsewhere, then what the system says.
// The hook reads the same (hook/HookSystem.h). QDir::homePath() reads them in another order on
// Windows, and answers "/" where HOME is not set.
QString homeFolder();

} // namespace highraven
