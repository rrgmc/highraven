#pragma once

#include <QtTypes>

#include <chrono>
#include <optional>

namespace highraven
{

// How long ago the user of this computer last used its keyboard or mouse. Nothing where that cannot
// be told. Asks the system each time and needs no permission; whoever decides by it takes a
// function, so that a test brings its own.
std::optional<std::chrono::milliseconds> systemIdleTime();

// From `last` to `now`, both from a clock of 32 bits that counts milliseconds and starts again
// after 49.7 days, as Windows' does.
std::chrono::milliseconds sinceTick(quint32 last, quint32 now);

} // namespace highraven
