package com.rangelreale.highraven.updates

import com.rangelreale.highraven.meaning.LinkKind
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.longOrNull
import com.rangelreale.highraven.meaning.mayOpen
import com.rangelreale.highraven.meaning.obj
import com.rangelreale.highraven.meaning.text
import java.time.Duration
import java.time.Instant

// The rules of personal-ai-shared's spec/update-check, which the desktop has from its C++ library:
// how the update.json of a release is read, and when one is newer.

/** A release that is newer than this app. */
data class Release(
    val version: String,
    /** Without the marks of Markdown. Can be empty. */
    val notes: String,
    /** The APK, or the page of the release when it has none. */
    val link: String,
)

private class Version(val numbers: List<String>, val prerelease: List<String>)

private val Written = Regex("[vV]?([0-9]+)\\.([0-9]+)\\.([0-9]+)(?:-([0-9A-Za-z.-]+))?(?:\\+([0-9A-Za-z.-]+))?")

private fun isNumber(text: String) = text.isNotEmpty() && text.all { it in '0'..'9' }

private fun versionOf(text: String): Version? {
    val parts = Written.matchEntire(text)?.groupValues ?: return null
    val numbers = parts.subList(1, 4)
    val prerelease = if (parts[4].isEmpty()) emptyList() else parts[4].split('.')
    val build = if (parts[5].isEmpty()) emptyList() else parts[5].split('.')
    fun hasLeadingZero(number: String) = isNumber(number) && number.length > 1 && number[0] == '0'
    if ((numbers + prerelease).any(::hasLeadingZero) || (prerelease + build).any(String::isEmpty)) return null
    return Version(numbers, prerelease)
}

/** Of any length, without leading zeros. */
private fun compareNumbers(one: String, other: String): Int =
    if (one.length != other.length) one.length.compareTo(other.length) else one.compareTo(other)

private fun compareParts(one: String, other: String): Int = when {
    isNumber(one) && isNumber(other) -> compareNumbers(one, other)
    isNumber(one) -> -1
    isNumber(other) -> 1
    else -> one.compareTo(other)
}

/** As Semantic Versioning orders them. Null when one of them is no version. */
internal fun compareVersions(one: String, other: String): Int? {
    val a = versionOf(one) ?: return null
    val b = versionOf(other) ?: return null
    a.numbers.zip(b.numbers, ::compareNumbers).find { it != 0 }?.let { return it }
    // A release is above its prereleases.
    if (a.prerelease.isEmpty() || b.prerelease.isEmpty()) return b.prerelease.size.compareTo(a.prerelease.size)
    a.prerelease.zip(b.prerelease, ::compareParts).find { it != 0 }?.let { return it }
    return a.prerelease.size.compareTo(b.prerelease.size)
}

private fun webLink(text: String): String? = text.takeIf { mayOpen(LinkKind.Web, it) }

/** What an update.json says. */
internal class Manifest private constructor(private val release: Release) {
    /** The release, when it is newer than the version that runs. */
    fun newerThan(current: String): Release? = release.takeIf { (compareVersions(it.version, current) ?: 0) > 0 }

    companion object {
        /** Null for what is no manifest that this version knows. */
        fun read(text: String): Manifest? {
            val json = jsonObjectOf(text) ?: return null
            if (json.longOrNull("schema") != 1L) return null
            val version = json.text("version").takeIf { versionOf(it) != null } ?: return null
            val page = webLink(json.text("url")) ?: return null
            val app = webLink(json.obj("assets").obj("android").text("url"))
            return Manifest(Release(version, plainNotes(json.text("notes")), app ?: page))
        }
    }
}

private val Day: Duration = Duration.ofDays(1)

/** Whether a day has passed. A clock that was set back counts as one. */
internal fun isDue(last: Instant?, now: Instant): Boolean = last == null || last > now || Duration.between(last, now) >= Day

private val Marks = listOf(
    Regex("(?m)^ {0,3}#{1,6} +") to "",
    Regex("(?m)^( *)[-*+] +") to "$1• ",
    Regex("!?\\[([^\\]]*)]\\([^)]*\\)") to "$1",
    Regex("\\*\\*([^*]+)\\*\\*") to "$1",
    Regex("`([^`]*)`") to "$1",
)

/** Markdown as a reader sees it, as far as our own notes use it. */
internal fun plainNotes(markdown: String): String =
    Marks.fold(markdown.replace("\r\n", "\n")) { text, (mark, by) -> text.replace(mark, by) }.trim()
