package com.rangelreale.highraven.meaning

import java.time.DateTimeException
import java.time.Instant
import java.time.LocalDateTime
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.time.temporal.ChronoUnit
import java.util.Locale

// Not \d, which takes the digits of every script on Android.
private val Rfc3339 = Regex(
    "([0-9]{4})-([0-9]{2})-([0-9]{2})[Tt ]([0-9]{2}):([0-9]{2}):([0-9]{2})(?:\\.([0-9]+))?" +
        "(?:[Zz]|([+-])([0-9]{2}):([0-9]{2}))",
)

private val Written = DateTimeFormatter.ofPattern("uuuu-MM-dd'T'HH:mm:ss.SSS'Z'", Locale.ROOT).withZone(ZoneOffset.UTC)

/** An RFC 3339 time, cut to milliseconds, or null when it is none. The first moment of 1970 is "not said". */
fun timeFromText(text: String): Instant? {
    val parts = Rfc3339.matchEntire(text)?.groupValues ?: return null
    val (year, month, day, hour, minute) = parts.subList(1, 6).map { it.toInt() }
    val second = parts[6].toInt()
    val milli = parts[7].take(3).padEnd(3, '0').toInt()
    val offsetHours = parts[9].ifEmpty { "0" }.toInt()
    val offsetMinutes = parts[10].ifEmpty { "0" }.toInt()
    // 60 is a leap second, which the systems' clocks do not have: it reads as the next second.
    if (second > 60 || offsetHours > 23 || offsetMinutes > 59) return null
    val local = try {
        LocalDateTime.of(year, month, day, hour, minute)
    } catch (_: DateTimeException) {
        return null
    }
    val offset = (offsetHours * 60L + offsetMinutes) * if (parts[8] == "-") -1 else 1
    return local.toInstant(ZoneOffset.UTC)
        .plusSeconds(second - offset * 60)
        .plusMillis(milli.toLong())
        .takeUnless { it == Instant.EPOCH }
}

/** "2026-12-18T10:30:00.000Z", always of the same width. */
fun timeToText(time: Instant): String = Written.format(time.truncatedTo(ChronoUnit.MILLIS))

/** For comparing: a time that is not known is before every other. */
internal fun Instant?.orOldest(): Instant = this ?: Instant.EPOCH
