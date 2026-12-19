#pragma once

#include "forge/ForgeConfig.h"
#include "forge/ForgeHttp.h"
#include "forge/ForgeItem.h"

#include <QJsonObject>

namespace highraven
{

// Asks about the items under the entry's token, as docs/collector.md, "GitHub" and "GitLab", say.
// Both wait for the answers, so they belong to a thread of their own (ForgeCalls).
ForgeAnswer askGitHub(const ForgeEntry &entry, const QList<ForgeItem> &items, ForgeHttp &http);
ForgeAnswer askGitLab(const ForgeEntry &entry, const QList<ForgeItem> &items, ForgeHttp &http);
// Checks whether the forge accepts the entry's token, without asking about any repository.
ForgeAnswer checkGitHub(const ForgeEntry &entry, ForgeHttp &http);
ForgeAnswer checkGitLab(const ForgeEntry &entry, ForgeHttp &http);

// How many items one call takes.
int maxItems(ForgeKind kind);

// For both.

// An answer that says nothing about the items, and leaves all of them for later.
ForgeAnswer noAnswer(ForgeAnswer::Outcome outcome, qsizetype itemCount, const QString &error = {});
// What a forge wrote, for the log: one short line, without the token in it.
QString forLog(const QString &text, const ForgeEntry &entry);
// An address that a click may open: http or https, and not endless. Else nothing.
QString cleanUrl(const QString &url);
// The name of a check, or the title of a pull request.
QString cleanText(const QString &text);

// {"limit", "remaining", "reset"} from headers that begin with `prefix`, when they are there.
std::optional<ForgeQuota> quotaIn(const QHttpHeaders &headers, const QString &prefix);
// How long Retry-After says to wait.
std::optional<std::chrono::seconds> retryAfterIn(const QHttpHeaders &headers);

} // namespace highraven
