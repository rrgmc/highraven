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
) {
    /** One that is not merged or closed, or a tag whose checks run: a release that goes on. */
    internal val isLive: Boolean
        get() = pulls.any { it.state != "merged" && it.state != "closed" } ||
            status?.tags.orEmpty().any { it.checks?.isRunning == true }
}

/**
 * Every one, the most recently touched first. Without the forges, a pull request that the session
 * linked is known by its number only.
 */
val Session.repoLines: List<RepoLine>
    get() {
        val placed = mutableSetOf<Int>()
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
                isActive = isWorkedIn(this, index) && !isStartingPoint(this, index),
            )
        }.toMutableList()
        forge.forEachIndexed { index, status ->
            if (index !in placed) lines += RepoLine(shortName(status.repo), status.repo, pulls = status.pulls, status = status)
        }
        val shown = lines.flatMap { line -> line.pulls.map { it.url } }.toMutableSet()
        for (link in pulls) {
            if (link.url in shown) continue
            var at = lines.indexOfFirst { it.repo == link.repo }
            if (at < 0) at = lines.indexOfFirst { it.name == shortName(link.repo) }
            if (at < 0) {
                lines += RepoLine(shortName(link.repo), link.repo)
                at = lines.lastIndex
            }
            lines[at] = lines[at].let { it.copy(pulls = it.pulls + PullStatus(url = link.url, number = link.number)) }
            shown += link.url
        }
        return lines
    }

/** Those that the session works in now, and those with a pull request that is not over. */
val Session.activeRepoLines: List<RepoLine> get() = repoLines.filter { it.isActive || it.isLive }

/** What a row has room for: one repository's first pull request, and how many others there are. */
data class RepoBrief(val line: RepoLine, val pull: PullStatus?, val others: Int)

/** Of the most recent repository that has a pull request, else of the most recent one. */
val Session.repoBrief: RepoBrief?
    get() {
        val lines = activeRepoLines
        val line = lines.find { it.pulls.isNotEmpty() } ?: lines.firstOrNull() ?: return null
        return RepoBrief(line, line.pulls.firstOrNull(), (lines.sumOf { it.pulls.size } - 1).coerceAtLeast(0))
    }

/**
 * With only the pull requests and checks, or only the repositories, as the view's switches say. Null
 * when nothing of it is left: a branch whose checks all passed is no news without its name.
 */
fun Session.repoBrief(repositories: Boolean, pulls: Boolean): RepoBrief? = when {
    repositories && pulls -> repoBrief
    repositories -> repoLines.find { it.isActive }?.let { RepoBrief(it, null, 0) }
    pulls -> repoBrief?.takeIf { it.pull != null }
        ?: activeRepoLines.find { line -> line.status?.commit?.checks?.let { it.isRunning || it.failed > 0 } == true }
            ?.let { RepoBrief(it, null, 0) }
    else -> null
}

/** The seconds until the checks end, as far as they were known at [polledAt]. Null when they do not tell. */
fun Checks.secondsLeft(polledAt: Instant?, now: Instant): Long? {
    if (running == 0 || etaSeconds == null) return null
    return etaSeconds - if (polledAt == null) 0 else Duration.between(polledAt, now).seconds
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
