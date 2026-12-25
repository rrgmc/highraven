#pragma once

#include "watcher/Agent.h"

#include <QByteArray>
#include <QDateTime>

namespace highraven
{

// Google Antigravity, its app and its command line (docs/antigravity.md). With AntigravityHooks,
// AntigravityTools and AntigravityTranscript the only place that knows its names and fields.
const Agent &antigravityAgent();

// Its hooks as neutral events (docs/antigravity.md, "Events used").
std::optional<AgentEvent> readAntigravityEvent(const HandOver &handOver);

// When a conversation was archived, by what the app notes of it (docs/antigravity.md, "The
// archive"). Invalid when it is not archived, or when that cannot be read.
QDateTime antigravityArchivedAt(const QByteArray &annotations);
// The title that the same file has. Empty when it has none.
QString antigravityTitle(const QByteArray &annotations);

} // namespace highraven
