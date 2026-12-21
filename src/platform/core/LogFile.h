#pragma once

#include <QString>

namespace highraven
{

// Keeps what this program logs in a file that only its owner can read, as well as on stderr. A
// program that a hook started has no stderr. Past 1 MB the file is kept as "<file>.1", in place of
// the one before, and begun again. In a folder that is there. One file at a time, for the whole
// process: false when another one is already open, or this one cannot be.
bool logToFile(const QString &file);

// Closes the file of logToFile(), and logs on stderr alone from here on. For a program that ends,
// or one that runs more than once in a process, as in the tests, so that its folder can be removed.
void stopLoggingToFile();

} // namespace highraven
