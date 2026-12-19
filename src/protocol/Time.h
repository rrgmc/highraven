#pragma once

#include <QString>
#include <QStringView>

#include <chrono>

namespace highraven
{

// A moment, in UTC, as events and sessions carry it. Milliseconds: finer parts are cut off.
using Time = std::chrono::sys_time<std::chrono::milliseconds>;

// "Never", or "not said". No session is from 1970.
inline constexpr Time kNoTime{};

constexpr bool isSet(Time time)
{
    return time != kNoTime;
}

// "2026-12-18T10:30:00.000Z", always of the same width, so that texts sort as the times do. Empty
// for kNoTime.
QString timeToText(Time time);

// Reads an RFC 3339 time, with or without a fraction, in UTC or with an offset. kNoTime when it is
// not one.
Time timeFromText(QStringView text);

} // namespace highraven
