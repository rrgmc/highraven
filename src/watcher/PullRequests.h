#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

struct ToolCall;

// Links to pull requests, and to merge requests, which are the same thing here, on any host. They
// are always given in one form, cut after the number and with the host in small letters:
// https://host/owner/repo/pull/12 or https://host/group/project/-/merge_requests/12.

// The most links that one call gives.
inline constexpr int kMaxPullRequests = 5;

// The links that a call which makes, shows or pushes a pull request names: gh, glab and git push in
// a shell, the same over MCP, and the agent's own tool for it. In the order they came, each once.
QStringList pullRequestsOf(const ToolCall &call);

// The links in `text`, as above.
QStringList pullRequestsIn(const QString &text);

// `text` read as one link and nothing else, or empty. A page, a query or a fragment after the
// number is dropped. For what a user gives.
QString pullRequestFrom(const QString &text);

} // namespace highraven
