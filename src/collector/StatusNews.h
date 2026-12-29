#pragma once

#include "protocol/Session.h"

#include <optional>

namespace highraven
{

// What there is to tell of how a session's work stands (docs/collector.md, "Notifications"). Unlike
// a wait, it is told once for what it is about, however often the session comes back to it.
struct StatusNews {
    QString kind;    // Notice::kind
    QString subject; // the same pull requests at the same commits give the same one

    bool operator==(const StatusNews &) const = default;
};

// The kinds of these notices.
const QStringList &statusNoticeKinds();

// Nothing for what is no news. The session has its `forge`, `status` and `work`.
std::optional<StatusNews> statusNews(const Session &session);

// Whether the session is over, and all of its merges came before its end: whoever ended it then had
// nothing left to wait for. By the forge's clock and that of the session's machine.
bool wasMergedBeforeItsEnd(const Session &session);

// When a forge last told of one of the session's pull requests. Not set when it never did.
Time lastPolled(const Session &session);

} // namespace highraven
