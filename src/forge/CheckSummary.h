#pragma once

#include "forge/ForgeItem.h"
#include "protocol/Forge.h"

#include <QHash>

namespace highraven
{

// How many seconds a check took when it last passed, by its name.
using CheckDurations = QHash<QString, int>;

// Counts the checks, as the API gives them. Nothing for a commit that has none. The time left is
// the longest of the running ones', as of `now`, and not given when one of them has no duration.
// They are overdue once all of them run over a minute longer than that.
std::optional<Checks> summaryOf(const QList<ForgeCheck> &checks, const CheckDurations &durations,
                                Time now);

// Of the checks that passed and say when they ran.
CheckDurations durationsOf(const QList<ForgeCheck> &checks);

} // namespace highraven
