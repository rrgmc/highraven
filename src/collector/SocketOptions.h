#pragma once

#include <QtTypes>

#include <chrono>

namespace highraven
{

// Ends a TCP connection whose peer has not acknowledged what was sent for this long. False when the
// system refuses.
bool setUnacknowledgedLimit(qintptr socket, std::chrono::seconds limit);

} // namespace highraven
