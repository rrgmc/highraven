package com.rangelreale.highraven.meaning

/** The longest title, in characters. The collector refuses a longer one. */
const val MAX_TITLE = 80

/** What the collector is asked to call a session: a title of mine, or the agent's own again when [text] is null. */
data class NewTitle(val text: String?)

/**
 * What was [typed] as the title of a session, in a field that began with the title [before]. Null when it asks for
 * nothing: then the session gets no title of mine, also when its agent changed its own meanwhile
 * (docs/protocol.md, "My own titles").
 */
fun Session.newTitle(before: String, typed: String): NewTitle? {
    val text = cleanLine(typed, MAX_TITLE)
    return when {
        text == cleanLine(before, MAX_TITLE) || text == title -> null
        text.isNotEmpty() && !(isRenamed && text == originalTitle) -> NewTitle(text)
        else -> NewTitle(null).takeIf { isRenamed }
    }
}
