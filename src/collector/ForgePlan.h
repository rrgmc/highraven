#pragma once

#include "collector/ForgeSession.h"
#include "forge/ForgeItem.h"

#include <QSet>

#include <map>

namespace highraven
{

// One question that is due, and whose answer ForgePoller stores.
struct ForgeWork {
    QString key;  // names the question
    QString repo; // as ForgeTables has it
    ForgeItem item;
    Time since{}; // since when it has waited; not set for one that was never asked
};

// What to ask now, by the entry of the ForgeConfig, those that waited longest first
// (docs/collector.md, "What is polled"). `low` has the entries whose token has little of its quota
// left. `tried` says when a question was last asked in vain, so that one which always fails never
// keeps the others from their turn.
std::map<int, QList<ForgeWork>> dueWork(const QList<ForgeSession> &sessions,
                                        const ForgeTables &tables, const QSet<int> &low,
                                        const QHash<QString, Time> &tried, Time now);

} // namespace highraven
