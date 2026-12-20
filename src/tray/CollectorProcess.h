#pragma once

#include "platform/core/AppPaths.h"

#include <QProcess>

namespace highraven
{

// What differs between the systems for the collector that the app starts (CollectorStarter.h).

// Before it starts: it gets no console window, and no signal or end of the app's reaches it, so it
// goes on when the app crashes. Its stderr is a pipe to the app, which that breaks: writing to it
// then fails, and does not end it.
void prepareCollectorProcess(QProcess &process);

// Whether this computer's collector is a Windows service, running or not. Always false elsewhere.
bool hasCollectorService(const AppPaths &paths);

} // namespace highraven
