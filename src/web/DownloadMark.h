#pragma once

#include <QString>

namespace highraven
{

// Marks a file that a page gave as one from the internet, as browsers do, so that the system checks
// it before it runs: Gatekeeper on macOS, SmartScreen on Windows. Qt WebEngine does not (seen with
// 6.10.3 on macOS 27.3). Linux has no such mark. False when it could not be set, as on a disk that
// keeps none.
bool markAsDownload(const QString &path);

} // namespace highraven
