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

/**
 * How long a report shows at most once I asked something else, counted from the report: so many of
 * its intervals, or this time for one that names none.
 */
internal const val INTERVALS_SHOWN = 3L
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
    /**
     * What the session waits for with nobody knowing how long, such as "!123 merges". The time left is then
     * only of the work that follows, and stands still. Never without such a time.
     */
    val after: String = "",
    /** How often it reports: 0 when it does so only when it is asked. */
    val everySeconds: Int = 0,
    /** When that ends by itself. */
    val until: Instant? = null,
    val goal: String = "",
    /** What it works on. */
    val now: String = "",
    val next: String = "",
    val steps: List<Task> = emptyList(),
) {
    val isEmpty: Boolean get() = copy(everySeconds = 0, until = null) == Progress()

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
        say("after", after)
        if (everySeconds > 0) put("every_seconds", JsonPrimitive(everySeconds))
        say("until", until)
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
                json.reportSeconds("eta_seconds"),
                if (json.reportSeconds("eta_seconds") > 0) cleanLine(json.text("after"), MAX_TEXT) else "",
                json.reportSeconds("every_seconds"),
                json.time("until").takeIf { json.reportSeconds("every_seconds") > 0 },
                cleanLine(json.text("goal"), MAX_TEXT),
                cleanLine(json.text("now"), MAX_TEXT),
                cleanLine(json.text("next"), MAX_TEXT),
                tasksFrom(json.objects("steps")),
            ).takeUnless { it.isEmpty }
        }
    }
}

/** A time that a report gives, or 0 for one that cannot be. */
internal fun JsonObject.reportSeconds(key: String): Int = int(key).takeIf { it in 1..MAX_SECONDS } ?: 0

/** The most steps that a bar draws one by one. */
const val MOST_DRAWN_STEPS = 12

/**
 * What a session's line of progress shows: its agent's own list of tasks while it works, what it
 * reported, or both together (docs/protocol.md, "Progress"). With neither, the jobs of its checks that
 * go on: each is a step, or each stage of many.
 */
data class ShownProgress(
    val source: Source,
    val percent: Int? = null,
    val isGuess: Boolean = false,
    val done: Int = 0,
    val total: Int = 0,
    val step: String = "",
    /** Else it is the one in progress in the list. */
    val isStepReported: Boolean = false,
    /**
     * The list may be out of date, or I asked something else since the report. With both it is only the list,
     * as a report that is out of date gives way to it.
     */
    val isOld: Boolean = false,
    /** When the step of the list began, or the report was made. */
    val since: Instant? = null,
    /**
     * [reportedLeft], or else the most of [Session.listLeft], or [checksLeft]. From 0 down it is overdue, by so
     * much; 0 when nobody knows by how much.
     */
    val secondsLeft: Long? = null,
    /** The least of [Session.listLeft]: "~20–60 min". */
    val secondsLeftFrom: Long? = null,
    /** Of the checks: more work may follow them. */
    val isLeftAtLeast: Boolean = false,
    /** [Progress.after], when the time left is of the report. */
    val leftAfter: String = "",
    /** One for each step of the list, when they are few enough. */
    val steps: List<TaskStatus> = emptyList(),
    /** Of checks: how much of each step is done, in percent. */
    val shares: List<Int> = emptyList(),
    /** Where it stopped before its list was done. Its bar is gray, but the time of its checks is not old. */
    val isStopped: Boolean = false,
) {
    enum class Source { Tasks, Report, Both, Checks }

    /** Whether it says more than a text. The time left is one too, though it has no bar. */
    val hasNumbers: Boolean get() = total > 0 || percent != null || secondsLeft != null

    val hasBar: Boolean get() = steps.isNotEmpty() || percent != null

    val hasReport: Boolean get() = source == Source.Report || source == Source.Both
    val hasTasks: Boolean get() = source == Source.Tasks || source == Source.Both
    val isOfChecks: Boolean get() = source == Source.Checks

    /** The report's percentage and time left are as old as the report, also beside an old list. */
    val isShareOld: Boolean get() = isOld && source != Source.Both
    val isLeftOld: Boolean get() = isShareOld && !isStopped

    /** The time that it should have taken is over, and it still goes on. */
    val isOverdue: Boolean get() = secondsLeft != null && secondsLeft <= 0

    /**
     * Its own figure says more than its steps do, so it has a bar over theirs. One that was counted
     * does not, unless the steps may be out of date.
     */
    val hasOwnShare: Boolean get() = steps.isNotEmpty() && percent != null && (isGuess || (isOld && source == Source.Both))
}

/** Whether its count is that of this list, so that a badge with "2/4" would only say it again. */
fun ShownProgress.hasCountOf(tasks: List<Task>): Boolean = total > 0 && total == tasks.size && done == tasks.completed

/**
 * Reports that come at an interval: when the next one does, unless the last one was sent, and when
 * they end by themselves, when they do.
 */
data class ReportSchedule(val due: Instant?, val ends: Instant?) {
    companion object {
        /** By a report of [at]. Null when none is to come any more: the time is over, or one was left out. */
        internal fun after(at: Instant?, everySeconds: Int, until: Instant?, now: Instant): ReportSchedule? {
            if (everySeconds <= 0 || at == null || now >= at.plusSeconds(2L * everySeconds)) return null
            if (until != null && now >= until) return null
            val next = at.plusSeconds(everySeconds.toLong())
            return ReportSchedule(next.takeIf { until == null || it <= until }, until)
        }
    }
}

/** When its next progress report comes, when they do at an interval. */
fun Session.progressSchedule(now: Instant): ReportSchedule? =
    progress?.takeIf { state != SessionState.Ended }?.let { ReportSchedule.after(progressCountsFrom, it.everySeconds, it.until, now) }

/** The same of its summaries. */
fun Session.summarySchedule(now: Instant): ReportSchedule? =
    if (summary.isEmpty() || state == SessionState.Ended) null
    else ReportSchedule.after(listOfNotNull(summaryAt, summaryResumedAt).maxOrNull(), summaryEverySeconds, summaryUntil, now)

/** It stopped before its list was done, and what it reported since does not say more, on a line of its own. */
fun Session.hasUnfinishedTasks(now: Instant): Boolean =
    state != SessionState.Working && state != SessionState.Ended &&
        tasks.any { it.status != TaskStatus.Completed } &&
        (progressAt.orOldest() < tasksAt.orOldest() || reportToShow(now) == null)

/**
 * How many seconds it may still need, by what it reported (docs/protocol.md, "Progress"). Below 0
 * for how long that time is over while it still works. Null when it did not say, or when the report says
 * nothing of now.
 */
fun Session.reportedLeft(now: Instant): Long? {
    val eta = progress?.etaSeconds ?: 0
    val from = progressCountsFrom
    if (eta == 0 || progress?.percent == 100 || from == null) return null
    if (state == SessionState.Ended) return null
    // While nothing goes on, the work that is left stays as much as it was.
    val isStopped = state in setOf(SessionState.Finished, SessionState.Idle, SessionState.NeedsInput, SessionState.Error)
    val until = if (isStopped) minOf(stateSince ?: now, now) else now
    if (isProgressOutdated(now)) return null
    // The work has not begun, and nobody knows when it will.
    if (progress?.after.orEmpty().isNotEmpty()) return eta.toLong()
    val left = eta - Duration.between(from, until).seconds.coerceAtLeast(0)
    // Overdue is only what goes on, and is not all done by its count either.
    return left.takeIf { it > 0 || !(isStopped || progress?.share == 100) }
}

/** How long a session that only has a task of its own counts as active after its last event. */
private val ACTIVE_WITHIN = Duration.ofMinutes(10)

/** Something happens in it now: a turn, a subagent, or a task of its own that is not silent (docs/protocol.md, "Active now"). */
fun Session.isActiveNow(now: Instant): Boolean = when {
    isStuck || isStale -> false
    state == SessionState.Working -> true
    state != SessionState.Background -> false
    subagents > 0 -> true
    // A wait on CI alone is the forge's work.
    !background -> false
    Duration.between(lastEventAt.orOldest(), now) <= ACTIVE_WITHIN -> true
    // It said not long ago how far it is, and that the rest waits for nothing.
    else -> progress != null && progress.percent != 100 && progress.after.isEmpty() && !isProgressOutdated(now) &&
        (progressSchedule(now) != null || (reportedLeft(now) ?: 0) > 0)
}

/** How many seconds its checks that go on, [goingChecks], still run, the longest of them. 0 when they are overdue. */
fun Session.checksLeft(now: Instant): Long? =
    goingChecks(now).mapNotNull { (checks, polledAt) -> checks.secondsLeft(polledAt, now) }.maxOrNull()

/** After longer than this without a poll nobody knows whether checks still go on. */
private val CHECKS_KNOWN_FOR = Duration.ofMinutes(20)

/**
 * The checks that go on of its open pull requests, of its tags and of a branch without a pull request, with when
 * they were polled. Not those of the default branch, which are not its own. Those of one commit count once.
 */
private fun Session.goingChecks(now: Instant): List<Pair<Checks, Instant?>> {
    val commits = mutableSetOf<String>()
    fun going(checks: Checks?, sha: String, polledAt: Instant?): Pair<Checks, Instant?>? {
        if (checks == null || !checks.isRunning) return null
        if (polledAt != null && Duration.between(polledAt, now) >= CHECKS_KNOWN_FOR) return null
        return if (sha.isEmpty() || commits.add(sha)) checks to polledAt else null
    }
    return forge.flatMap { repo ->
        repo.pulls.filter { it.isOpen }.mapNotNull { going(it.checks, it.headSha, it.polledAt) } +
            repo.tags.mapNotNull { going(it.checks, it.sha, it.polledAt) } +
            listOfNotNull(repo.commit?.takeUnless { it.isOnDefaultBranch }?.let { going(it.checks, it.sha, it.polledAt) })
    }
}

/** How far those checks are. Null for one that stopped before its list was done, as that says more. */
private fun Session.checksProgress(now: Instant): ShownProgress? {
    if (state == SessionState.Ended) return null
    // One at work gets here with no step of its list going on.
    if (state != SessionState.Working && tasks.completed < tasks.size) return null
    val going = goingChecks(now).ifEmpty { return null }
    val done = going.sumOf { (checks, _) -> checks.passed.toLong() + checks.failed }
    val total = going.sumOf { (checks, _) -> checks.counted }
    val left = checksLeft(now)
    val areAllKnown = going.none { (checks, _) -> checks.pieces.isEmpty() }
    // Those of several commits in one order: done, running, queued.
    val pieces = going.flatMap { (checks, _) -> checks.pieces }
        .takeIf { areAllKnown && it.size <= MOST_DRAWN_STEPS }.orEmpty()
        .map { statusOf(it) to it.share(now) }
        .sortedBy { (status, _) -> CHECKS_ORDER.indexOf(status) }
    return ShownProgress(
        source = ShownProgress.Source.Checks,
        percent = (done * 100 / total).toInt(),
        done = done.toInt(),
        total = total.toInt(),
        secondsLeft = left,
        // Other jobs may follow those that run.
        isLeftAtLeast = left != null,
        steps = pieces.map { it.first },
        shares = pieces.map { it.second },
    )
}

private val CHECKS_ORDER = listOf(TaskStatus.Completed, TaskStatus.Failed, TaskStatus.InProgress, TaskStatus.Pending)

private fun statusOf(job: Checks.Job): TaskStatus = when (job.state) {
    "passed" -> TaskStatus.Completed
    "failed" -> TaskStatus.Failed
    "running" -> TaskStatus.InProgress
    else -> TaskStatus.Pending
}

/** Null when neither its list of tasks nor a report says anything of now, and no checks go on. */
fun Session.shownProgress(now: Instant): ShownProgress? {
    val shown = listOrReport(now)?.let { if (it.secondsLeft == null) it else it.copy(leftAfter = progress?.after.orEmpty()) }
        ?: return checksProgress(now)
    val hasOwn = (shown.secondsLeft ?: 0) > 0
    if (hasOwn || shown.isShareOld || shown.percent == 100 || state == SessionState.Ended) return shown
    return withLeft(shown, now)
}

/** With the time of its own list or of its checks, when [shown] has none or one that is over. */
private fun Session.withLeft(shown: ShownProgress, now: Instant): ShownProgress {
    // That its own time is over says more than a guess by other lists.
    val list = if (shown.secondsLeft == null) listLeft(now) else null
    // Work goes on after the checks as a rule, so theirs is the least that it takes.
    val checks = checksLeft(now)
    return when {
        list != null && (checks == null || checks <= list.most) ->
            shown.copy(secondsLeft = list.most, secondsLeftFrom = maxOf(list.least, checks ?: 0L))
        checks != null && (shown.secondsLeft == null || checks > 0) ->
            shown.copy(secondsLeft = checks, isLeftAtLeast = true)
        else -> shown
    }
}

/** Where it stopped in its list, with the time left of what still goes on. */
fun Session.stoppedProgress(now: Instant): ShownProgress? {
    if (!hasUnfinishedTasks(now)) return null
    return withLeft(shownTasks(null).copy(isOld = true, isStopped = true), now)
}

/**
 * What a row shows as its time left: of its work or its checks, or else of its pull request in a merge queue, the
 * longest of them. Null when it shows none.
 */
fun Session.shownLeft(now: Instant): ShownProgress? =
    shownProgress(now)?.takeIf { it.secondsLeft != null } ?: stoppedProgress(now)?.takeIf { it.secondsLeft != null } ?: queueProgress(now)

private fun Session.queueProgress(now: Instant): ShownProgress? {
    if (state == SessionState.Ended) return null
    val left = forge.flatMap { it.pulls }
        .filter { it.polledAt == null || Duration.between(it.polledAt, now) < CHECKS_KNOWN_FOR }
        .mapNotNull { it.queueLeft(now) }
        .maxOrNull() ?: return null
    return ShownProgress(ShownProgress.Source.Checks, secondsLeft = left)
}

/**
 * The bar over its list of tasks in its details: that of the lists while it works, and a gray one when it stopped
 * before the list was done. Null while a report shows, which has a bar of its own.
 */
fun Session.tasksBar(now: Instant): ShownProgress? = when {
    reportToShow(now) != null -> null
    // The checks are with the repositories, and the list is all done.
    else -> stoppedProgress(now) ?: shownProgress(now)?.takeUnless { it.isOfChecks }
}

private fun Session.listOrReport(now: Instant): ShownProgress? {
    // In another state the list says where it stopped, not what goes on.
    val step = tasks.current?.takeIf { state == SessionState.Working }
    val report = reportToShow(now) ?: return step?.let(::shownTasks)
    if (step == null) return shownReport(report, now)
    val list = shownTasks(step)
    // A report that is out of date gives way to the list.
    if (isProgressOutdated(now)) return list
    // The list counts for the share only when it is true, and work of it that goes on is not all done.
    val hasPercent = list.isOld || (report.percent != null && report.percent < 100)
    val said = if (list.isOld) report.current else if (progressAt.orOldest() >= tasksAt.orOldest()) report.now else ""
    val isStepReported = said.isNotEmpty()
    return list.copy(
        source = ShownProgress.Source.Both,
        percent = if (hasPercent) report.share else list.percent,
        isGuess = hasPercent && report.isGuess,
        step = said.ifEmpty { list.step },
        isStepReported = isStepReported,
        since = if (isStepReported) progressAt else list.since,
        secondsLeft = reportedLeft(now),
    )
}

private fun Session.shownTasks(step: Task?): ShownProgress = ShownProgress(
    source = ShownProgress.Source.Tasks,
    percent = tasks.completed * 100 / tasks.size,
    done = tasks.completed,
    total = tasks.size,
    step = step?.text.orEmpty(),
    isOld = tasksMayBeOutOfDate,
    since = step?.startedAt,
    steps = if (tasks.size <= MOST_DRAWN_STEPS) tasks.map { it.status } else emptyList(),
)

/** Its percentage, or else that of its count. */
private val Progress.share: Int? get() = percent ?: if (total > 0) (done * 100L / total).toInt() else null

private fun Session.shownReport(report: Progress, now: Instant): ShownProgress = ShownProgress(
    source = ShownProgress.Source.Report,
    percent = report.share,
    isGuess = report.isGuess,
    done = report.done,
    total = report.total,
    step = report.current,
    isStepReported = true,
    isOld = isProgressOutdated(now),
    since = progressAt,
    secondsLeft = reportedLeft(now),
)
