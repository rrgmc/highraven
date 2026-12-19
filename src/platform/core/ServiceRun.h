#pragma once

#include "platform/core/ServiceStates.h"

#include <QString>

#include <functional>

namespace highraven
{

// Runs `work` in this thread, the main one, as the Windows service `name`, in the process that the
// service manager started for it. `work` calls running() once it serves, and runs the application's
// event loop, which is quit when the service has to stop or the computer shuts down. It gives the
// exit code once everything is closed: 0, or a number of our own, after which the service manager
// starts it again.
//
// Needs a QCoreApplication. False when no service manager started this process. Windows only.
bool runAsService(const QString &name, const std::function<quint32(ServiceStates &)> &work);

} // namespace highraven
