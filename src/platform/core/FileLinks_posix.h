#pragma once

#include <QString>

namespace highraven
{

// Follows the links at the end of `path`, down to a file, a folder or nothing. Gives false for one
// that another user of this computer made, and says so in `error`, which may be null.
bool followLinks(QString *path, QString *error);

} // namespace highraven
