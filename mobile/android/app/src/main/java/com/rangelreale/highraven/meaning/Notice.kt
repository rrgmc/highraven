package com.rangelreale.highraven.meaning

import java.time.Instant
import kotlinx.serialization.json.JsonObject

/** Something the collector decided to tell me, as separate fields and never as finished text. */
data class Notice(
    /** Grows, and is never used again. */
    val id: Long,
    /**
     * "needs_input", "may_need_input", "error", "stuck", "ci_failed", "pr_merged", "pr_blocked",
     * "ready_to_merge", "all_merged", "tag_passed", "pushed", "not_landed", or one of a newer collector
     */
    val kind: String,
    val time: Instant?,
    val sessionId: String,
    val title: String = "",
    val project: String = "",
    val machine: String = "",
    /** When the session waits on one. */
    val question: String = "",
    /** What the session waits for, as [Needs.reason] has it. */
    val reason: String = "",
    /** For the kinds that tell of it: which pull request, and why. */
    val status: WorkStatus = WorkStatus(),
    /** What began the wait, the same on every collector. Empty when it does not say. */
    val waitEventId: String = "",
) {
    companion object {
        // Whether it has to be claimed is for computers: a viewer shows each notice that it gets.
        fun fromJson(json: JsonObject) = Notice(
            json.long("id"),
            json.text("kind"),
            json.time("time"),
            json.text("session"),
            json.text("title"),
            json.text("project"),
            json.text("machine"),
            json.text("question"),
            json.text("reason"),
            WorkStatus.fromJson(json.obj("status")),
            json.text("wait_event_id"),
        )
    }
}

/** The notices of the last hour that nobody has acted on. */
data class NoticeList(
    val notices: List<Notice>,
    /** The ID of the last one there was, also when it is not among them. */
    val newest: Long,
) {
    companion object {
        fun fromJson(json: JsonObject) = NoticeList(json.objects("notices").map(Notice::fromJson), json.long("newest"))
    }
}
