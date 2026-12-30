package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.Needs
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.Texts
import java.security.MessageDigest

/**
 * What a notification says, as on the desktop (docs/design.md, "What a notification looks like"):
 *
 *     shop
 *     Fix the tray icon
 *     Should I merge it?
 */
data class NoticeLines(
    val title: String,
    /** Empty without a project. */
    val subtitle: String,
    val text: String,
)

/** A notice as text. */
object NoticeText {
    /** Empty for a kind that this version does not know. [reason] is what the session waits for. */
    fun heading(kind: String, reason: String = ""): String = when (kind) {
        "needs_input" -> if (reason == Needs.APPROVAL) "Needs approval" else "Needs input"
        "may_need_input" -> "May need input"
        "error" -> "Error"
        "stuck" -> "Possibly stuck"
        "ci_failed" -> "CI failed"
        "pr_merged" -> "Merged"
        "pr_blocked" -> "PR blocked"
        "ready_to_merge" -> "Ready to merge"
        "all_merged" -> "All merged"
        "tag_passed" -> "Tag passed"
        "pushed" -> "Pushed"
        "not_landed" -> "Not landed"
        "turn_finished" -> "Turn finished"
        else -> ""
    }

    /** Of a line among the notifications: there is always one. */
    fun state(kind: String, reason: String = ""): String = heading(kind, reason).ifEmpty { "Notified" }

    /**
     * The project goes without its owner, and the computer is left out. [showsStatus] is whether a picture beside
     * the text shows the status. Only then a question goes without its "Needs input".
     */
    fun lines(notice: Notice, showsStatus: Boolean): NoticeLines {
        val heading = heading(notice.kind, notice.reason)
        val title = notice.title.ifEmpty { "a session" }
        val about = Texts.asked(notice.reason, notice.question).ifEmpty { Texts.reason(notice.status) }
        if (notice.project.isEmpty()) return NoticeLines(joined(heading, title), "", about)
        val isQuestion = notice.kind == "needs_input" && about.isNotEmpty()
        return NoticeLines(Texts.project(notice.project), title, joined(if (isQuestion && showsStatus) "" else heading, about))
    }

    private fun joined(vararg parts: String) = parts.filter { it.isNotEmpty() }.joinToString(": ")
}

/** What the picture of a notification has for a project without an icon of its own. */
object ProjectSign {
    private val BETWEEN = Regex("[^\\p{L}\\p{N}]+")

    /** "PA" of "example/personal-assistant", "SH" of "example/shop". */
    fun initialsOf(project: String): String {
        val words = Texts.project(project).split(BETWEEN).filter { it.isNotEmpty() }
        // Whole characters, also those outside of the basic plane.
        fun first(word: String, count: Int) = word.substring(0, word.offsetByCodePoints(0, minOf(count, word.codePointCount(0, word.length))))
        return when (words.size) {
            0 -> "?"
            1 -> first(words[0], 2)
            else -> first(words[0], 1) + first(words[1], 1)
        }.uppercase()
    }

    // Dark enough for white letters. Never changed, and the same as on the desktop: a project keeps the one that
    // it has.
    private val COLORS = listOf(
        "#3730a3", "#0f766e", "#9d174d", "#1d4ed8", "#4d7c0f", "#6b21a8", "#9a3412", "#155e75", "#334155", "#166534", "#a21caf",
        "#713f12",
    )

    /** Always the same for one name, on every device. */
    fun colorOf(project: String): String {
        val hash = MessageDigest.getInstance("SHA-256").digest(project.lowercase().toByteArray())
        return COLORS[hash[0].toUByte().toInt() % COLORS.size]
    }
}
