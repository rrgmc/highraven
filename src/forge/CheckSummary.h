#pragma once

#include "forge/ForgeItem.h"
#include "forge/RunTimes.h"
#include "protocol/Forge.h"

#include <QList>

#include <optional>

namespace highraven
{

// Counts the checks, as the API gives them. Nothing for a commit that has none. The time left is
// that of secondsToEnd(): they are overdue once they take over a minute longer than `runs` did.
std::optional<Checks> summaryOf(const QList<ForgeCheck> &checks, const QList<PastRun> &runs,
                                const CheckDurations &durations, Time now);

// Of the checks that passed and say when they ran.
CheckDurations durationsOf(const QList<ForgeCheck> &checks);

} // namespace highraven
