#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/InstanceLock.h"

#include <chrono>
#include <functional>

namespace highraven
{

// For the program with an icon. Hooks can have started the headless version before Windows gets to
// the logon entries, and that one shows no icon: so the tray version asks it to give way, waits
// until it has, and goes on in its place. What arrives in between is in the spool or in the
// senders' queues.
//
// `start` is the app's own, which takes the lock: it is tried until it gives something else than
// AlreadyRunning, or until `limit`. Another copy with an icon is left alone, and then this gives
// AlreadyRunning at once.
InstanceLock::Result startOrTakeOver(const AppPaths &paths, App app,
                                     const std::function<InstanceLock::Result()> &start,
                                     std::chrono::milliseconds limit = std::chrono::seconds(20));

} // namespace highraven
