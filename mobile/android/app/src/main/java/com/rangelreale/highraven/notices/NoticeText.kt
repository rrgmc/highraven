package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.Waiting
import com.rangelreale.highraven.meaning.isLeftOut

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

/** Whether the notice is about its pull requests, and not about the session's own work. */
fun isAboutPulls(kind: String): Boolean = when (kind) {
    "ci_failed", "pr_merged", "pr_blocked", "ready_to_merge", "all_merged", "not_landed" -> true
    else -> false
}

/** Whether it tells of a session that needs input. */
fun isQuestion(kind: String): Boolean = kind == "needs_input" || kind == "may_need_input"

/** Whether what a notice told of is over, by which sessions wait now. That says nothing of other kinds. */
fun isSettled(kind: String, session: String, waiting: Waiting): Boolean =
    isQuestion(kind) && session !in waiting.needInput && session !in waiting.meanwhile

/**
 * Whether what a notice told of is over, by what the collector says of its [session] now: null for
 * one that is archived or gone. What only tells of something that happened is never over by itself.
 */
fun isSettled(kind: String, session: Session?): Boolean {
    if (session == null) return true
    fun isNoMore(what: StatusKind) = when (session.status.kind) {
        // A question comes before a pull request, which may be as it was behind it.
        what, StatusKind.NeedsYou, StatusKind.SetAside, StatusKind.Unknown -> false
        else -> session.statusAfterWork?.kind != what
    }
    // I put off what it waits for, or its level leaves it out: it notifies again when it may need me
    // for something else.
    if (session.isLeftOut && (isQuestion(kind) || kind == "error" || kind == "stuck")) return true
    return when (kind) {
        "needs_input", "may_need_input" -> session.state != SessionState.NeedsInput && !session.asksMeanwhile
        "error" -> session.state != SessionState.Error
        "stuck" -> !session.isStuck
        "ci_failed", "pr_blocked" -> isNoMore(StatusKind.PullBlocked)
        "ready_to_merge" -> isNoMore(StatusKind.ReadyToMerge)
        "not_landed" -> isNoMore(StatusKind.NotLanded)
        else -> false
    }
}
