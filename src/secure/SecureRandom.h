#pragma once

#include <QByteArray>

#include <functional>

namespace highraven
{

// Bytes from the system's own secure source, for keys, tokens and what pairing depends on. Not
// QRandomGenerator, which prefers the processor's generator to the system's. When the system has
// none to give, the program ends: there is nothing safe to go on with.
QByteArray secureRandom(qsizetype count);

// Where a class takes its random bytes from, so that a test can give it known ones.
using RandomSource = std::function<QByteArray(qsizetype)>;

} // namespace highraven
