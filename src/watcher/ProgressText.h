#pragma once

#include "protocol/Progress.h"

#include <QString>

#include <optional>

namespace highraven
{

// Reads the reply to /highraven-progress (docs/watcher.md, "On demand"), and what Claude writes for
// an automatic report ("How far it is, automatically"):
//
//   Progress: 65%
//   Steps: 13/20
//   ETA: 1h 30m
//   Every: 10m
//   Goal: Move the settings pages
//   Now: Accounts page
//   Next: Notifications page
//   - [x] General page (2)
//   - [~] Accounts page
//   - [ ] Notifications page (3)
//
// "65 percent" is the same as "65%". Any of them can be missing, and a line that is none of them is
// passed over. The percentage is the one that is written, which is a guess. Without one it is worked
// out from the list with its sizes from 1 to 3, when that has all the steps, else from the count. A
// range of times, "30-45m", counts as its middle. Nothing when the reply has none of these lines.
std::optional<Progress> progressIn(const QString &reply);

} // namespace highraven
