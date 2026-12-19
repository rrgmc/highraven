#pragma once

#include <QString>

namespace highraven
{

// Keeps what this program logs in a file that only its owner can read, as well as on stderr. A
// program that a hook started has no stderr. Past 1 MB the file is kept as "<file>.1", in place of
// the one before, and begun again. In a folder that is there. Once only, for the whole process.
void logToFile(const QString &file);

} // namespace highraven
