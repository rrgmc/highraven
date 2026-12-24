#pragma once

namespace highraven
{

// Before Qt WebEngine starts. On macOS it looks into Google Chrome's folders for the module for
// copy-protected video, and the system then tells the user that this program was blocked from the
// data of other apps (seen with Qt 6.10.3 on macOS 27.3). Afterwards it does not look, and has no
// such module. Elsewhere nothing.
void leaveChromeFoldersAlone();

} // namespace highraven
