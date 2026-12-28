package com.rangelreale.highraven.meaning

/** The longest question, in characters. */
const val MAX_LINE = 300

private const val MAX_SHOWN_NAME = 64

// What Qt calls white space. Kotlin's isWhitespace() takes some control characters too.
internal fun isSpace(c: Char): Boolean = when (c) {
    in '\t'..'\r', ' ', '\u0085', '\u00a0' -> true
    else -> c.category == CharCategory.SPACE_SEPARATOR || c.category == CharCategory.LINE_SEPARATOR ||
        c.category == CharCategory.PARAGRAPH_SEPARATOR
}

private fun withoutControls(text: String) = text.filter { it.category != CharCategory.CONTROL || isSpace(it) }

/**
 * Whether a character shows nothing, or changes the order in which the others show, so that a text
 * could read differently from what it holds. Not the two that join letters and emoji or keep them
 * apart (U+200C and U+200D). The same as on the desktop (src/protocol/Text.cpp).
 */
private fun isHidden(character: Int): Boolean = when (character) {
    0xad, 0x34f, 0x61c, 0x115f, 0x1160, 0x17b4, 0x17b5, 0x180e, 0x200b, 0x200e, 0x200f, in 0x202a..0x202e,
    in 0x2060..0x206f, 0x3164, 0xfeff, 0xffa0, in 0xfff9..0xfffb, in 0xe0000..0xe007f,
    -> true
    else -> false
}

private fun withoutHidden(text: String): String = buildString(text.length) {
    var at = 0
    while (at < text.length) {
        val character = text.codePointAt(at)
        if (!isHidden(character)) appendCodePoint(character)
        at += Character.charCount(character)
    }
}

/** Runs of white space as one space, and none at the ends. */
private fun oneLine(text: String): String = buildString {
    for (c in text) {
        if (!isSpace(c)) append(c) else if (isNotEmpty() && last() != ' ') append(' ')
    }
}.removeSuffix(" ")

/** The first [count] characters. One that takes two places in a String is never cut in half. */
private fun firstCharacters(text: String, count: Int): String =
    if (text.codePointCount(0, text.length) <= count) text else text.take(text.offsetByCodePoints(0, count))

/**
 * [text] as one line of at most [maxLength] characters: control characters and hidden ones are
 * dropped, and a longer line is cut, ending in "…". Doing it again changes nothing.
 */
fun cleanLine(text: String, maxLength: Int = MAX_LINE): String {
    val line = oneLine(withoutHidden(withoutControls(text)))
    if (firstCharacters(line, maxLength) == line) return line
    return firstCharacters(line, maxLength - 1).trim(::isSpace) + "…"
}

/** For names, IDs and folders: without control characters and white space around it, and cut. */
fun cleanName(text: String, maxLength: Int): String =
    firstCharacters(withoutControls(text).trim(::isSpace), maxLength).trim(::isSpace)

/**
 * Whether the name of a machine or a collector may be shown as it is. One from another program that
 * may not is refused, not repaired: it stands beside a number that a person compares.
 */
fun isShownName(name: String): Boolean = name.isNotEmpty() && name == toShownName(name)

/** Makes one's own name fit: no control or formatting characters, and at most 64 places. */
fun toShownName(text: String): String {
    val line = oneLine(text)
    val name = StringBuilder()
    var at = 0
    while (at < line.length) {
        val character = line.codePointAt(at)
        val size = Character.charCount(character)
        if (isShown(character)) {
            if (name.length + size > MAX_SHOWN_NAME) break
            name.appendCodePoint(character)
        }
        at += size
    }
    // What was left out may have stood between two spaces.
    return oneLine(name.toString()).ifEmpty { "unnamed" }
}

private fun isShown(character: Int): Boolean = character == ' '.code || when (Character.getType(character).toByte()) {
    Character.CONTROL, Character.FORMAT, Character.SURROGATE, Character.PRIVATE_USE, Character.UNASSIGNED,
    Character.SPACE_SEPARATOR, Character.LINE_SEPARATOR, Character.PARAGRAPH_SEPARATOR,
    -> false
    else -> true
}
