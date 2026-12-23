package com.rangelreale.highraven.meaning

import java.io.InputStream

/** An icon that a pill can have. Its shapes are SVG path data in a box of 24 by 24. */
class LibraryIcon(
    /** "lucide:laptop", "brand:claude" */
    val id: String,
    val title: String,
    /** A logo's, as "rrggbb"; empty for a line icon. */
    val colour: String,
    val keywords: String,
    /** How [fill] is filled. */
    val isEvenOdd: Boolean,
    /** Drawn with a round pen 2 wide. */
    val lines: String,
    val fill: String,
)

/**
 * The bundled icons: general line icons and logos (docs/pills.md, "The icon set"). The same as the
 * desktop's `iconlibrary` (src/ui/style/IconLibrary.h), with the same search.
 */
class IconLibrary(
    /** AI tools first, then the line icons, then the other logos. */
    val all: List<LibraryIcon>,
) {
    private val byId = all.associateBy { it.id }

    /** Null for an unknown ID, such as one from a newer version. */
    fun find(id: String): LibraryIcon? = byId[id]

    /**
     * The icons that have, for every word of [text], a word in their title or keywords that starts
     * with it. The one with [text] as its title comes first, then those whose title starts with it,
     * then those with it elsewhere in the title. All of them for an empty text.
     */
    fun search(text: String): List<LibraryIcon> {
        val words = text.split(' ', '\t', '\n').filter { it.isNotEmpty() }
        if (words.isEmpty()) return all
        val phrase = words.joinToString(" ")
        return all
            .filter { icon -> words.all { hasWordStart(icon.title, it) || hasWordStart(icon.keywords, it) } }
            .sortedBy { icon -> // which keeps the order of those with the same rank
                val at = icon.title.indexOf(phrase, ignoreCase = true)
                when {
                    at < 0 -> 3
                    at > 0 -> 2
                    icon.title.length > phrase.length -> 1
                    else -> 0
                }
            }
    }

    companion object {
        /** Reads `icons.tsv`: a line for each, with its ID, title, colour, keywords, rule, lines and fill. */
        fun read(from: InputStream): IconLibrary = IconLibrary(
            from.bufferedReader().useLines { lines ->
                lines.mapNotNull { line ->
                    val fields = line.split('\t')
                    if (fields.size < 7 || (fields[5].isEmpty() && fields[6].isEmpty())) return@mapNotNull null
                    LibraryIcon(fields[0], fields[1], fields[2], fields[3], fields[4] == "evenodd", fields[5], fields[6])
                }.toList()
            },
        )
    }
}

/** Whether a word of [text] starts with [start]: "git" is in "Git branch", not in "digit". */
private fun hasWordStart(text: String, start: String): Boolean {
    var at = text.indexOf(start, ignoreCase = true)
    while (at > 0 && text[at - 1].isLetterOrDigit()) at = text.indexOf(start, at + 1, ignoreCase = true)
    return at >= 0
}
