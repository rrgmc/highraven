package com.rangelreale.highraven.meaning

import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

private const val MAX_TEXT = 160
private const val MAX_COUNT = 1_000_000

/**
 * How far a session says that it is, when it is asked (docs/protocol.md, "Progress"). It sends what
 * it has at hand, so any of it can be missing.
 */
data class Progress(
    /** 0 to 100. */
    val percent: Int? = null,
    /** The percentage is the agent's; else it was counted. */
    val isGuess: Boolean = false,
    /** "13/20", when it has such a count: [total] is 0 for none. */
    val done: Int = 0,
    val total: Int = 0,
    val goal: String = "",
    /** What it works on. */
    val now: String = "",
    val next: String = "",
    val steps: List<Task> = emptyList(),
) {
    val isEmpty: Boolean get() = this == Progress()

    /** What it works on: [now], or else the step in progress, the next one, or the goal. */
    val current: String get() = now.ifEmpty { steps.current?.text ?: next.ifEmpty { goal } }

    fun toJson(): JsonObject = buildJsonObject {
        if (percent != null) put("percent", JsonPrimitive(percent))
        say("guess", isGuess)
        if (total > 0) {
            put("done", JsonPrimitive(done))
            put("total", JsonPrimitive(total))
        }
        say("goal", goal)
        say("now", now)
        say("next", next)
        say("steps", steps.map { it.toJson() })
    }

    companion object {
        /** Null when it says nothing at all. */
        fun fromJson(json: JsonObject): Progress? {
            val percent = json.longOrNull("percent")?.coerceIn(0, 100)?.toInt()
            val total = json.int("total").coerceIn(0, MAX_COUNT)
            return Progress(
                percent,
                percent != null && json.flag("guess"),
                json.int("done").coerceIn(0, total),
                total,
                cleanLine(json.text("goal"), MAX_TEXT),
                cleanLine(json.text("now"), MAX_TEXT),
                cleanLine(json.text("next"), MAX_TEXT),
                tasksFrom(json.objects("steps")),
            ).takeUnless { it.isEmpty }
        }
    }
}

/**
 * What a session's line of progress shows: its agent's own list of tasks while it works, or what it
 * reported, whichever says more now.
 */
data class ShownProgress(
    val isReport: Boolean,
    val percent: Int?,
    val isGuess: Boolean,
    val done: Int,
    val total: Int,
    val step: String,
    /** The list may be out of date, or I asked something else since the report. */
    val isOld: Boolean,
    /** When the step of the list began, or the report was made. */
    val since: Instant?,
)

/** Null when neither its list of tasks nor a report says anything of now. */
val Session.shownProgress: ShownProgress?
    get() {
        // In another state the list says where it stopped, not what goes on.
        val step = tasks.current?.takeIf { state == SessionState.Working }
        // One that was all done says nothing of what I asked since.
        val report = progress?.takeUnless { isProgressOutdated && it.percent == 100 }
        val isListNewer = !tasksMayBeOutOfDate && (progressAt.orOldest() < tasksAt.orOldest() || isProgressOutdated)
        if (step != null && (report == null || isListNewer)) {
            val done = tasks.completed
            return ShownProgress(false, done * 100 / tasks.size, false, done, tasks.size, step.text, tasksMayBeOutOfDate, step.startedAt)
        }
        return report?.let {
            ShownProgress(true, it.percent, it.isGuess, it.done, it.total, it.current, isProgressOutdated, progressAt)
        }
    }
