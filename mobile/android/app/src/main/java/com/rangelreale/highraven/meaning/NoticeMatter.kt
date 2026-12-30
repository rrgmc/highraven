package com.rangelreale.highraven.meaning

// What a notice is about, by its kind, and when that is over: for the notifications of this device, and
// for the bell in a session's row. The desktop has the same in src/protocol/NoticeMatter.h.

/** Whether the notice is about its pull requests, tags and pushes, and not about the session's own work. */
fun isAboutPulls(kind: String): Boolean = when (kind) {
    "ci_failed", "pr_merged", "pr_blocked", "ready_to_merge", "all_merged", "tag_passed", "pushed", "not_landed" -> true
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
    fun isNoMore(what: WorkKind) = when (session.state) {
        // It says nothing of its work without a pull request while it asks something.
        SessionState.NeedsInput, SessionState.Error, SessionState.Unknown -> false
        else -> session.work?.kind != what
    }
    // I put off what it waits for, or its level leaves it out: it notifies again when it may need me
    // for something else.
    if (session.isLeftOut && (isQuestion(kind) || kind == "error" || kind == "stuck")) return true
    return when (kind) {
        "needs_input", "may_need_input" ->
            session.state != SessionState.NeedsInput && !session.asksMeanwhile && !session.stillAsks
        "error" -> session.state != SessionState.Error
        "stuck" -> !session.isStuck
        "ci_failed", "pr_blocked" -> isNoMore(WorkKind.PullBlocked)
        "ready_to_merge" -> isNoMore(WorkKind.ReadyToMerge)
        "not_landed" -> isNoMore(WorkKind.NotLanded)
        else -> false
    }
}

/** Whether two notices of one session are about the same matter, so that the newer one makes the other old. */
fun isSameMatter(kind: String, other: String): Boolean = kind == other || isQuestion(kind) && isQuestion(other)
