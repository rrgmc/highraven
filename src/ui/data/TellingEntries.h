#pragma once

#include "protocol/Activity.h"

#include <vector>

namespace highraven
{

// Whether an entry tells something, or only that a state changed or what another entry says too.
struct Telling {
    bool isTold = false;
    qint64 waitedSeconds =
        -1; // of a question: until it was answered; -1 when not known or not over

    bool operator==(const Telling &) const = default;
};

// For each of these entries, newest first, of one session or of many. A state that waits for me is
// told only where no question or failure explains it.
std::vector<Telling> tellingOf(const QList<Activity> &entries);

} // namespace highraven
