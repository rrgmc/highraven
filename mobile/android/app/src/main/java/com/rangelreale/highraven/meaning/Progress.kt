package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

private const val MAX_TEXT = 160
private const val MAX_COUNT = 1_000_000

/** The longest time that a report may give, 7 days: more is no rough figure of a session's work. */
private const val MAX_SECONDS = 7 * 24 * 60 * 60

/** How long a report that is out of date still shows. */
internal val OUTDATED_REPORT_SHOWS: Duration = Duration.ofHours(1)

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
    /** Until all of it is done, from when it said so: 0 for not known. */
    val etaSeconds: Int = 0,
    /** How often it reports: 0 when it does so only when it is asked. */
    val everySeconds: Int = 0,
    val goal: String = "",
    /** What it works on. */
    val now: String = "",
    val next: String = "",
    val steps: List<Task> = emptyList(),
) {
    val isEmpty: Boolean get() = copy(everySeconds = 0) == Progress()

    /** What it works on: [now], or else the step in progress, the next one, or the goal. */
    val current: String get() = now.ifEmpty { steps.current?.text ?: next.ifEmpty { goal } }

    fun toJson(): JsonObject = buildJsonObject {
        if (percent != null) put("percent", JsonPrimitive(percent))
        say("guess", isGuess)
        if (total > 0) {
            put("done", JsonPrimitive(done))
            put("total", JsonPrimitive(total))
        }
        if (etaSeconds > 0) put("eta_seconds", JsonPrimitive(etaSeconds))
        if (everySeconds > 0) put("every_seconds", JsonPrimitive(everySeconds))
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
                json.seconds("eta_seconds"),
                json.seconds("every_seconds"),
                cleanLine(json.text("goal"), MAX_TEXT),
                cleanLine(json.text("now"), MAX_TEXT),
                cleanLine(json.text("next"), MAX_TEXT),
                tasksFrom(json.objects("steps")),
            ).takeUnless { it.isEmpty }
        }

        /** 0 for one that cannot be. */
        private fun JsonObject.seconds(key: String): Int = int(key).takeIf { it in 1..MAX_SECONDS } ?: 0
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
    /** Of a report: [reportedLeft]. */
    val secondsLeft: Long? = null,
)

/** One that was all done says nothing of what I asked since. */
private fun Session.currentReport(now: Instant): Progress? =
    reportToShow(now)?.takeUnless { wasAskedSinceReport && it.percent == 100 }

/** It stopped before its list was done, and what it reported since does not say more, on a line of its own. */
fun Session.hasUnfinishedTasks(now: Instant): Boolean =
    state != SessionState.Working && state != SessionState.Ended &&
        tasks.any { it.status != TaskStatus.Completed } &&
        (progressAt.orOldest() < tasksAt.orOldest() || currentReport(now) == null)

/**
 * How many seconds it may still need, by what it reported (docs/protocol.md, "Progress"). Null when
 * it did not say, when that time is over, or when the report says nothing of now.
 */
fun Session.reportedLeft(now: Instant): Long? {
    val eta = progress?.etaSeconds ?: 0
    if (eta == 0 || progress?.percent == 100 || progressAt == null) return null
    val until = when (state) {
        SessionState.Ended -> return null
        // While nothing goes on, the work that is left stays as much as it was.
        SessionState.Finished, SessionState.Idle, SessionState.NeedsInput, SessionState.Error -> minOf(stateSince ?: now, now)
        else -> now
    }
    if (isProgressOutdated(now)) return null
    return (eta - Duration.between(progressAt, until).seconds.coerceAtLeast(0)).takeIf { it > 0 }
}

/** Null when neither its list of tasks nor a report says anything of now. */
fun Session.shownProgress(now: Instant): ShownProgress? {
    // In another state the list says where it stopped, not what goes on.
    val step = tasks.current?.takeIf { state == SessionState.Working }
    val report = currentReport(now)
    val isListNewer = !tasksMayBeOutOfDate && (progressAt.orOldest() < tasksAt.orOldest() || wasAskedSinceReport)
    if (step != null && (report == null || isListNewer)) {
        val done = tasks.completed
        return ShownProgress(false, done * 100 / tasks.size, false, done, tasks.size, step.text, tasksMayBeOutOfDate, step.startedAt)
    }
    return report?.let {
        ShownProgress(true, it.percent, it.isGuess, it.done, it.total, it.current, isProgressOutdated(now), progressAt, reportedLeft(now))
    }
}
