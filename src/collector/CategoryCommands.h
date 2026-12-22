#pragma once

#include "platform/core/AppPaths.h"

#include <QStringList>

namespace highraven
{

// "categories [...]" of highraven-collector: what the page Categories of the app's settings does,
// for a collector without a display. It speaks to the running collector, prints to stdout, and
// gives the exit code: 0 when done, 1 when not. Needs a QCoreApplication.

// For the usage: "categories [add <name> [<#rrggbb>]|...]".
extern const char *const kCategoryUsage;
// Whether these arguments, "categories" first, are such a command.
bool isCategoryCommand(const QStringList &arguments);
int runCategoryCommand(const AppPaths &paths, const QStringList &arguments);

} // namespace highraven
