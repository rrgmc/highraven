package com.rangelreale.highraven.meaning

import java.time.Instant

/** All pull requests of a session in one line: [SessionLook.Pulls.Summary]. */
data class PullsSummary(
    /**
     * Of the open ones together, and of the tags and commits whose checks run or failed. Null when none
     * of them counts, as a skipped one does not.
     */
    val checks: Checks?,
    /** Of the one that takes longest, of those that tell. */
    val secondsLeft: Long?,
    /** Those of one state each: the open ones, the drafts, and those that no forge told of. */
    val live: List<List<PullStatus>>,
    /** What the open ones and the drafts wait for: problems first, unless there is only one of them. */
    val waits: List<PullWait>,
    /** Those whose checks run or failed. */
    val tags: List<TagStatus>,
    /** The merged and the closed ones, as in [live]. */
    val over: List<List<PullStatus>>,
)

data class PullWait(
    val kind: Kind,
    /** How many of them do, or null when only one is open. */
    val count: Int?,
    /** Of that single one in the queue. */
    val place: Int = 0,
    /** Likewise: until it is merged. */
    val secondsLeft: Long? = null,
) {
    enum class Kind { Conflict, ChecksFailed, ChangesRequested, Approved, Queue }
}

/** A part of the line, the most important first. That is not the order in which they show. */
enum class SummaryPart(override val wire: String) : Named {
    Bar("bar"),
    Percent("percent"),
    Open("open"),
    Conflict("conflict"),
    ChangesRequested("changes_requested"),
    TimeLeft("left"),

    /** The red in the bar says it too. */
    ChecksFailed("failing"),

    /** The drafts, and those that no forge told of. */
    OtherLive("other_live"),
    Approved("approved"),
    Queue("queue"),
    Tag("tag"),
    Over("over"),
    ;

    companion object {
        /**
         * Which of [parts], each with its width, show in [room]. What is less important than the time left
         * shows only when nothing was left out before it, or "1 approved" would hide that there is more.
         */
        fun fitting(parts: List<Pair<SummaryPart, Int>>, gap: Int, room: Int): List<Boolean> {
            val fits = MutableList(parts.size) { false }
            var left = room + gap
            var isWhole = true
            for (at in parts.indices.sortedBy { parts[it].first }) {
                val (part, width) = parts[at]
                fits[at] = width + gap <= left && (isWhole || part <= TimeLeft)
                if (fits[at]) left -= width + gap else isWhole = false
            }
            return fits
        }
    }
}

/** For any look that has [SessionLook.Pulls.Summary]. Null when there is nothing to say. */
fun Session.pullsSummary(now: Instant): PullsSummary? {
    val lines = activeRepoLines(now)
    val pulls = lines.flatMap { it.pulls }
    val tags = lines.flatMap { it.status?.tags.orEmpty() }.filter { it.checks.isNews }
    val commits = lines.mapNotNull { it.ownCommit }.filter { it.checks.isNews }
    if (pulls.isEmpty() && tags.isEmpty() && commits.isEmpty()) return null
    val open = pulls.filter { it.isOpen }
    val checks = open.map { it.checks to it.polledAt } + tags.map { it.checks to it.polledAt } + commits.map { it.checks to it.polledAt }
    val groups = pulls.groupBy { it.place }.toSortedMap()
    return PullsSummary(
        checks = checks.mapNotNull { it.first }.together(),
        secondsLeft = checks.mapNotNull { (one, polledAt) -> one?.secondsLeft(polledAt, now) }.maxOrNull(),
        live = groups.headMap(MERGED).values.toList(),
        waits = open.singleOrNull()?.waits(now) ?: open.waits,
        tags = tags,
        over = groups.tailMap(MERGED).values.toList(),
    )
}

/** Of those that are done, passed or failed, so that it is 100 only when all are. */
val Checks.percentDone: Int
    get() = ((passed.toLong() + failed) * 100 / counted.coerceAtLeast(1)).toInt()

private fun List<Checks>.together(): Checks? = Checks(
    passed = sumOf { it.passed },
    failed = sumOf { it.failed },
    running = sumOf { it.running },
    queued = sumOf { it.queued },
).takeIf { it.counted > 0 }

/** Those that all passed say nothing without a pull request. */
private val Checks?.isNews: Boolean get() = this != null && (isRunning || failed > 0)

private const val MERGED = 3

private val PullStatus.place: Int
    get() = when {
        isOpen -> if (isDraft) 1 else 0
        state == "merged" -> MERGED
        state == "closed" -> MERGED + 1
        else -> 2
    }

/** The bar says it of failed checks. */
private fun PullStatus.waits(now: Instant): List<PullWait> =
    listOf(PullWait.Kind.Approved, PullWait.Kind.ChangesRequested, PullWait.Kind.Conflict, PullWait.Kind.Queue)
        .filter { waitsFor(it) }
        .map { PullWait(it, count = null, place = mergeQueue, secondsLeft = queueLeft(now)) }

private val List<PullStatus>.waits: List<PullWait>
    get() = PullWait.Kind.entries.map { kind -> PullWait(kind, count { it.waitsFor(kind) }) }.filter { it.count != 0 }

private fun PullStatus.waitsFor(kind: PullWait.Kind): Boolean = when (kind) {
    PullWait.Kind.Conflict -> mergeable == "conflicting"
    PullWait.Kind.ChecksFailed -> checks.hasFailed
    PullWait.Kind.ChangesRequested -> review == "changes_requested"
    PullWait.Kind.Approved -> review == "approved"
    PullWait.Kind.Queue -> mergeQueue > 0
}
