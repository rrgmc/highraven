#pragma once

namespace highraven
{

// Before Qt WebEngine starts. On Windows it ends the program when the working folder is
// C:\Windows\System32, which the Explorer gives a program that it starts by its path, as a setup
// does (seen with Qt 6.10.3 in Mirante Pages). So the program's own folder becomes the working
// folder. Elsewhere nothing.
void leaveSystemFolder();

} // namespace highraven
