#pragma once

namespace highraven
{

class AppPaths;

// Whether this copy may leave its folder and change the system for the user: start at logon,
// register itself for notifications, show one. A test copy (--data) may not, and nothing that runs
// with HIGHRAVEN_NO_SYSTEM set, as every test does: whatever a test does wrong, the desktop of
// whoever runs it stays as it is.
bool maySetUpSystem(const AppPaths &paths);
// The same for what a test copy may do as well, since it does it only when told to, and under names
// of its own: being a Windows service.
bool maySetUpSystem();

} // namespace highraven
