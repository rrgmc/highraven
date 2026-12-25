#pragma once

#include <QString>

namespace highraven
{

struct Session;

// What a notice is about, by its kind, and when that is over (docs/design.md, "Notifications"): for
// the notifications of this computer, and for the bell in a session's line. The phones have the
// same rule: `isSettled` in NoticeMatter.kt and NoticeText.swift.

// Whether two notices of one session are about the same matter, so that the newer one makes the
// other old.
bool isSameMatter(const QString &kind, const QString &other);
// Whether the matter is over, by what the collector says of the session now: null for one that is
// archived or gone. What only tells of something that happened is never over by itself.
bool isMatterSettled(const QString &kind, const Session *session);
// The same for one that is looked at again and again. Checks of a tag, or that are not required,
// are in no status, so that none says either when they are over. `wasTrue` begins as false, and
// keeps whether the collector has said of the session what the notice says.
bool isMatterOver(const QString &kind, const Session *session, bool &wasTrue);

} // namespace highraven
