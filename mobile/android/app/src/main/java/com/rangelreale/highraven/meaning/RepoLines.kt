package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant

/**
 * One of a session's repositories with what the forges say of it, or the pull requests of one that
 * it does not work in. The same lines as in a row of the desktop.
 */
data class RepoLine(
    /** "shop" */
    val name: String,
    /** "github.com/example/shop"; can be empty */
    val repo: String,
    /** Within the session's folder; empty for the folder itself, or when it does not work there. */
    val dir: String = "",
    /** Or the commit, for a detached head. */
    val branch: String = "",
    val pulls: List<PullStatus> = emptyList(),
    val status: RepoStatus? = null,
    /** The session works in it. */
    val isActive: Boolean = false,
    /** When the session last edited or committed there. */
    val changedAt: Instant? = null,
    /** The session does not work in it, or only looks at it while it changes another. */
    val isFaded: Boolean = false,
) {
    /** What matters most is first: where checks run, then where the session works, then an open pull request. */
    internal val rank: Int
        get() = when {
            hasRunningChecks -> 0
            isActive -> 1
            pulls.any { it.isOpen } -> 2
            else -> 3
        }

    private val hasRunningChecks: Boolean
        get() = pulls.any { it.isOpen && it.checks?.isRunning == true } ||
            status?.commit?.checks?.isRunning == true || hasRunningTag

    private val hasRunningTag: Boolean get() = status?.tags.orEmpty().any { it.checks?.isRunning == true }

    /** One that is not merged or closed, or a tag whose checks run: a release that goes on. */
    internal val isLive: Boolean
        get() = pulls.any { it.state != "merged" && it.state != "closed" } || hasRunningTag
}

/**
 * Every one, the most important first ([RepoLine.rank]). Those of one rank go by when the session
 * last changed them, then by when it last looked. Without the forges, a pull request that the
 * session linked is known by its number only.
 */
val Session.repoLines: List<RepoLine>
    get() {
        val placed = mutableSetOf<Int>()
        val active = repos.indices.filter { isWorkedIn(this, it) && !isStartingPoint(this, it) }
        val changesOne = active.any { isChangedIn(this, it) }
        val lines = repos.mapIndexed { index, repo ->
            val at = forge.indexOfFirst { it.dir == repo.dir && it.repo == repo.repo }
            if (at >= 0) placed += at
            val status = forge.getOrNull(at)
            RepoLine(
                name = when {
                    repo.repo.isNotEmpty() -> shortName(repo.repo)
                    repo.dir != "." -> shortName(repo.dir)
                    else -> shortName(project)
                },
                repo = repo.repo,
                dir = repo.dir.takeUnless { it == "." }.orEmpty(),
                branch = repo.branch.ifEmpty { repo.headSha.take(7) },
                pulls = status?.pulls.orEmpty(),
                status = status,
                isActive = index in active,
                changedAt = repo.changedAt,
                isFaded = index !in active || (changesOne && !isChangedIn(this, index)),
            )
        }.toMutableList()
        forge.forEachIndexed { index, status ->
            if (index !in placed) {
                lines += RepoLine(shortName(status.repo), status.repo, pulls = status.pulls, status = status, isFaded = true)
            }
        }
        val shown = lines.flatMap { line -> line.pulls.map { it.url } }.toMutableSet()
        for (link in pulls) {
            if (link.url in shown) continue
            var at = lines.indexOfFirst { it.repo == link.repo }
            if (at < 0) at = lines.indexOfFirst { it.name == shortName(link.repo) }
            if (at < 0) {
                lines += RepoLine(shortName(link.repo), link.repo, isFaded = true)
                at = lines.lastIndex
            }
            lines[at] = lines[at].let { it.copy(pulls = it.pulls + PullStatus(url = link.url, number = link.number)) }
            shown += link.url
        }
        return lines.sortedWith(compareBy<RepoLine> { it.rank }.thenByDescending { it.changedAt.orOldest() })
    }

/**
 * Those that the session is busy with now, and those with a pull request that is not over. Without the
 * pull requests that are old news, or a session that goes on for weeks fills its row with them.
 */
fun Session.activeRepoLines(now: Instant): List<RepoLine> =
    repoLines.map { line -> line.copy(pulls = line.pulls.filterNot { isOldNews(it, now) }) }.filter { !it.isFaded || it.isLive }

/** How long a row shows a pull request after the session last linked it. */
private val showOver = Duration.ofHours(24)

/** No forge told of it: it can be open. */
private val showUnknown = Duration.ofDays(3)

/** An open one never is, nor one whose link has no time. */
private fun Session.isOldNews(pull: PullStatus, now: Instant): Boolean {
    if (pull.isOpen) return false
    val linkedAt = pulls.find { it.url == pull.url }?.linkedAt ?: return false
    val isOver = pull.state == "merged" || pull.state == "closed"
    return Duration.between(linkedAt, now) >= if (isOver) showOver else showUnknown
}

/** What a row has room for: one repository's first pull request, and how many others there are. */
data class RepoBrief(val line: RepoLine, val pull: PullStatus?, val others: Int)

/** Of the most important repository that has a pull request, else of the most important one. */
fun Session.repoBrief(now: Instant): RepoBrief? {
    val lines = activeRepoLines(now)
    val line = lines.find { it.pulls.isNotEmpty() } ?: lines.firstOrNull() ?: return null
    return RepoBrief(line, line.pulls.firstOrNull(), (lines.sumOf { it.pulls.size } - 1).coerceAtLeast(0))
}

/**
 * With only the pull requests and checks, or only the repositories, as the layout says. Null
 * when nothing of it is left: a branch whose checks all passed is no news without its name.
 */
fun Session.repoBrief(repositories: Boolean, pulls: Boolean, now: Instant): RepoBrief? = when {
    repositories && pulls -> repoBrief(now)
    repositories -> repoLines.find { !it.isFaded }?.let { RepoBrief(it, null, 0) }
    pulls -> repoBrief(now)?.takeIf { it.pull != null }
        ?: activeRepoLines(now).find { line -> line.status?.commit?.checks?.let { it.isRunning || it.failed > 0 } == true }
            ?.let { RepoBrief(it, null, 0) }
    else -> null
}

/** While checks run, a poll comes every minute (docs/collector.md, "What is polled"). */
private const val NEXT_POLL_WITHIN = 120

/**
 * The seconds until the checks end, as far as they were known at [polledAt]. From 0 down when they are
 * overdue, by so much, or 0 when nobody knows by how much. Only a poll can tell that they are: until the next one
 * they are in their last second. Null when they do not tell, or when no poll
 * came since they should have ended.
 */
fun Checks.secondsLeft(polledAt: Instant?, now: Instant): Long? {
    if (running + queued == 0) return null
    val since = if (polledAt == null) 0L else Duration.between(polledAt, now).seconds
    if (isOverdue) return if (overdueSeconds > 0) (-overdueSeconds - since).coerceAtMost(0) else 0
    if (etaSeconds == null) return null
    val left = etaSeconds - since
    return left.takeIf { it > -NEXT_POLL_WITHIN }?.coerceAtLeast(1)
}

/**
 * How many seconds it still takes in the merge queue. Null when it is not known, or when no poll came since it
 * should have been merged.
 */
fun PullStatus.queueLeft(now: Instant): Long? {
    if (!isOpen || mergeQueue == 0 || mergeQueueSeconds == 0) return null
    val since = if (polledAt == null) 0L else Duration.between(polledAt, now).seconds
    return (mergeQueueSeconds - since).takeIf { it > -NEXT_POLL_WITHIN }?.coerceAtLeast(1)
}

/**
 * The main checkout, while the session works in a worktree of the same repository: it is only where
 * the work starts from.
 */
private fun isStartingPoint(session: Session, index: Int): Boolean {
    val repo = session.repos[index]
    return !repo.isWorktree && repo.repo.isNotEmpty() && session.repos.withIndex().any { (at, other) ->
        other.isWorktree && other.repo == repo.repo && isWorkedIn(session, at)
    }
}

private fun shortName(repo: String) = repo.substringAfterLast('/')
