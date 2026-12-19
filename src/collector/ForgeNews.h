#pragma once

#include "collector/ForgeSession.h"
#include "collector/NoticeRules.h"

namespace highraven
{

// What an answer of the forges sets off besides what shows: the notices, and the end of the waits
// on CI (docs/collector.md, "Notices"; docs/protocol.md, "Waiting on CI").

struct DueNotice {
    QString sessionId;
    QString kind;    // Notice::kind
    QString subject; // "github.com/example/shop@<commit>" or "github.com/example/shop#7"

    bool operator==(const DueNotice &) const = default;
};

// The notices for what `changed` makes of `before`. Only a change that was seen to happen gives
// one: nothing for what is seen for the first time, nor when it was last seen over 30 minutes ago.
QList<DueNotice> dueNotices(const QList<ForgeSession> &sessions, const ForgeTables &before,
                            const ForgeTables &changed, const NoticeRules &rules, Time now);

// Why the session's wait on CI is over: "merged", "closed" or "failed". Empty while it is not.
QString waitEnd(const ForgeSession &session, const ForgeTables &tables);

} // namespace highraven
