#pragma once

#include "protocol/Session.h"

#include <QString>

#include <vector>

namespace highraven
{

// One line of the list of a session's subagents.
struct SubagentLine {
    SubagentRun run;
    int depth = 0;      // how many subagents are above it
    bool asks = false;  // it waits for my answer
    QString name = {};  // its task, or its type when that is not known
    QString about = {}; // what else is known of it
    bool isOver() const { return isSet(run.endedAt); }
};

struct SubagentList {
    // Each under the one that started it, in the order of their starts. One whose parent is not
    // listed any more stands by itself.
    std::vector<SubagentLine> lines;
    qint64 others = 0; // that run too, and of which nothing else is known
};

// Those that run, and for a while those that ended. The phone apps have the same rules
// (tests/cases/subagents.json).
SubagentList subagentsOf(const Session &session, Time now);

} // namespace highraven
