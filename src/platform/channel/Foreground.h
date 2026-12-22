#pragma once

#include <QtTypes>

namespace highraven
{

// Lets the process with that ID put its window in front and take the keyboard. Windows takes that
// right only from the program that has it now, such as one that the user has just started or
// clicked. Does nothing for a number that is no process's, and nothing elsewhere.
void allowForeground(qint64 processId);

} // namespace highraven
