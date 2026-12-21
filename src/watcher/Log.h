#pragma once

#include <QLoggingCategory>

namespace highraven
{

// What Watcher logs. Never a prompt, a reply or a tool's output: name an event by its ID.
Q_DECLARE_LOGGING_CATEGORY(watcherLog)

} // namespace highraven
