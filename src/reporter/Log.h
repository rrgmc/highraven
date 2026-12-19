#pragma once

#include <QLoggingCategory>

namespace highraven
{

// What Reporter logs. Never a prompt, a reply or a tool's output: name an event by its ID.
Q_DECLARE_LOGGING_CATEGORY(reporterLog)

} // namespace highraven
