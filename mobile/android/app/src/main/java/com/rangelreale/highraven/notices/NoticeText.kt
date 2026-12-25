package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.Texts

/**
 * A notice as text, as the desktop has it (docs/collector.md, "Notifications"):
 *
 *     Needs input: Fix the tray icon
 *     Should I merge it? (example/shop, laptop)
 */
object NoticeText {
    /** Empty for a kind that this version does not know. */
    fun heading(kind: String): String = when (kind) {
        "needs_input" -> "Needs input"
        "may_need_input" -> "May need input"
        "error" -> "Error"
        "stuck" -> "Possibly stuck"
        "ci_failed" -> "CI failed"
        "pr_merged" -> "Merged"
        "pr_blocked" -> "PR blocked"
        "ready_to_merge" -> "Ready to merge"
        "all_merged" -> "All merged"
        "not_landed" -> "Not landed"
        "turn_finished" -> "Turn finished"
        else -> ""
    }

    /** Of a line among the notifications: there is always one. */
    fun state(kind: String): String = heading(kind).ifEmpty { "Notified" }

    fun title(notice: Notice): String =
        listOf(heading(notice.kind), notice.title.ifEmpty { "a session" }).filter { it.isNotEmpty() }.joinToString(": ")

    fun body(notice: Notice): String {
        val place = listOf(notice.project, notice.machine).filter { it.isNotEmpty() }.joinToString(", ")
        val about = Texts.asked(notice.reason, notice.question).ifEmpty { Texts.reason(notice.status) }
        return when {
            about.isEmpty() -> place
            place.isEmpty() -> about
            else -> "$about ($place)"
        }
    }
}
