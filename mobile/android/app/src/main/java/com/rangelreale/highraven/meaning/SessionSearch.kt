package com.rangelreale.highraven.meaning

/**
 * What was typed to find sessions (docs/design.md, "Searching"): each of its words has to be in one,
 * in any case. "#123" finds a pull request by its number and only that, and "123" that or any text
 * that has it.
 */
class SessionSearch(text: String = "") {
    /** As it was typed, without the spaces around it. */
    val text: String = text.trim()

    private class Term(
        val text: String,
        /** Of a pull request, or 0. */
        val number: Int,
        val isPull: Boolean,
    )

    private val terms = this.text.split(Spaces).filter { it.isNotEmpty() }.map { word ->
        val isMarked = word.length > 1 && (word[0] == '#' || word[0] == '!')
        val number = (if (isMarked) word.drop(1) else word).takeIf(Number::matches)?.toIntOrNull() ?: 0
        Term(word, number.coerceAtLeast(0), isMarked && number > 0)
    }

    val isEmpty: Boolean get() = terms.isEmpty()

    fun matches(session: Session): Boolean = terms.all { term ->
        (term.number > 0 && session.hasPull(term.number)) || (!term.isPull && session.has(term.text))
    }

    override fun equals(other: Any?) = other is SessionSearch && other.text == text
    override fun hashCode() = text.hashCode()

    private companion object {
        val Spaces = Regex("\\s+")
        val Number = Regex("[+-]?[0-9]+")
    }
}

private fun Session.hasPull(number: Int): Boolean =
    pulls.any { it.number == number } || forge.any { repo -> repo.pulls.any { it.number == number } }

private fun Session.has(text: String): Boolean {
    fun String.has() = contains(text, ignoreCase = true)
    return title.has() || originalTitle.has() || project.has() || machine.has() || account.has() || agent.has() || category.name.has() ||
        summary.has() || cwd.has() || Texts.badge(this).has() || needs?.message.orEmpty().has() ||
        attention?.note.orEmpty().has() ||
        repos.any { it.repo.has() || it.branch.has() } ||
        pulls.any { it.url.has() } ||
        forge.any { repo -> repo.pulls.any { it.url.has() || it.title.has() || it.headBranch.has() } }
}
