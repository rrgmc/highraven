#pragma once

#include "protocol/Progress.h"

#include <QString>

#include <optional>

namespace highraven
{

// Reads the reply to /highraven-progress (docs/watcher.md, "On demand"):
//
//   65% · 13/20 · 1h 30m · every 10m · Accounts page
//
// The time can be only of the work that follows a wait: "1h left after !123 merges".
// Any of the parts can be missing, and those that are none of the first four are what it works on.
// The first line that has at least one of those four counts.
//
// What Claude writes for an automatic report ("How far it is, automatically") has a line for each:
//
//   Progress: 65%
//   Steps: 13/20
//   ETA: 1h 30m after !123 merges
//   Every: 10m
//   Goal: Move the settings pages
//   Now: Accounts page
//   Next: Notifications page
//   - [x] General page (2)
//   - [~] Accounts page
//   - [ ] Notifications page (3)
//
// "65 percent" is the same as "65%". Any of them can be missing, and a line that is none of them is
// passed over. The percentage is the one that is written, which is a guess. Without one it is
// worked out from the list with its sizes from 1 to 3, when that has all the steps, else from the
// count. A range of times, "30-45m", counts as its middle. Nothing when the reply has none of these
// lines.
std::optional<Progress> progressIn(const QString &reply);

// While reports come at an interval, a session also says how far it is when it reaches a milestone
// of its work, on a line of its own:
//
//   High Raven: 65% · 13/20 · 45m left · Accounts page
inline const QString kMilestone = QStringLiteral("High Raven:");
// The last such line of a text.
std::optional<Progress> milestoneIn(const QString &text);
// Without those lines, for who looks at how a reply ends.
QString withoutMilestones(const QString &text);

// The seconds in "45m", "1h 30m", "about 2 hours" or "30-45 min". Nothing for one without a unit,
// or that cannot be: no time is better than a wrong one.
std::optional<int> reportTime(const QString &text);

} // namespace highraven
