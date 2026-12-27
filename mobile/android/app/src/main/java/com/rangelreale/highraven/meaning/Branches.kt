package com.rangelreale.highraven.meaning

import java.time.Instant

/** The branches of a session that have a line each, and how many others there are. */
data class Branches(
    /** With only the pull requests, tags and commits that show. */
    val lines: List<RepoLine>,
    val more: Int,
    /** How many of those have a problem. */
    val problems: Int,
)

/**
 * For a look that gives each branch a line, up to a number of them; else null. Those with a problem
 * come first, and so do the pull requests with one within a line ([RepoLine.items]). Which checks
 * show is [SessionLook.shows].
 */
fun Session.branches(look: SessionLook, now: Instant): Branches? {
    val most = look.mostBranches ?: return null
    val lines = linesFor(look.pulls, now).startingWith { it.hasProblem }
    val rest = lines.drop(most)
    return Branches(lines.take(most).map { it.showing(look.pulls) }, rest.size, rest.count { it.hasProblem })
}

/**
 * For a look that has one line for all branches, or only for the pull requests; else null. Null too
 * when nothing of it is left.
 */
fun Session.repoBrief(look: SessionLook, now: Instant): RepoBrief? {
    val repositories = when (look.repositories) {
        SessionLook.Repositories.OneLine -> true
        SessionLook.Repositories.Hidden -> false
        SessionLook.Repositories.AtMost, SessionLook.Repositories.All -> return null
    }
    if (look.pulls != SessionLook.Pulls.Problems) return repoBrief(repositories, look.pulls == SessionLook.Pulls.All, now)
    val lines = linesFor(look.pulls, now)
    val line = lines.find { line -> line.pulls.any { it.isProblem } }
        ?: lines.find { it.hasProblem }
        ?: lines.firstOrNull()?.takeIf { repositories }
        ?: return null
    val others = lines.sumOf { one -> one.pulls.count { it.isProblem } } - 1
    return line.showing(look.pulls).let { RepoBrief(it, it.pulls.firstOrNull(), others.coerceAtLeast(0)) }
}

/** Those that the session is busy with, and the others only for what shows of them. */
private fun Session.linesFor(pulls: SessionLook.Pulls, now: Instant): List<RepoLine> = when (pulls) {
    SessionLook.Pulls.All -> activeRepoLines(now)
    SessionLook.Pulls.Problems -> repoLines.filter { !it.isFaded || it.hasProblem }
    SessionLook.Pulls.Hidden -> repoLines.filter { !it.isFaded }
}

private fun RepoLine.showing(shown: SessionLook.Pulls): RepoLine {
    // A tag that names the commit has the same checks.
    val commit = status?.commit?.takeIf { commit -> status.tags.none { it.sha == commit.sha } }
    return when (shown) {
        SessionLook.Pulls.All -> copy(status = status?.copy(commit = commit))
        SessionLook.Pulls.Problems -> copy(
            pulls = pulls.filter { it.isProblem },
            status = status?.copy(commit = commit?.takeIf { it.isProblem }, tags = status.tags.filter { it.isProblem }),
        )
        SessionLook.Pulls.Hidden -> copy(pulls = emptyList(), status = status?.copy(commit = null, tags = emptyList()))
    }
}

/** What the forges say of a line. A commit has only its checks. */
sealed interface ForgeItem {
    data class Pull(val pull: PullStatus) : ForgeItem

    data class Tag(val tag: TagStatus) : ForgeItem

    data class Commit(val commit: CommitStatus) : ForgeItem
}

private val ForgeItem.isRunning: Boolean
    get() = when (this) {
        is ForgeItem.Pull -> pull.checks.takeIf { pull.isOpen }
        is ForgeItem.Tag -> tag.checks
        is ForgeItem.Commit -> commit.checks
    }?.isRunning == true

/**
 * In the order they show: those whose checks run, then the pull requests, the tags and the commit.
 * In a list, which has a [look], the pull requests with a problem are before all of them, and what
 * runs keeps its place when checks are hidden.
 */
fun RepoLine.items(look: SessionLook? = null): List<ForgeItem> {
    val tags = status?.tags.orEmpty()
    // A tag that names the commit has the same checks.
    val commit = status?.commit?.takeIf { commit -> tags.none { it.sha == commit.sha } }
    val all = pulls.map(ForgeItem::Pull) + tags.map(ForgeItem::Tag) + listOfNotNull(commit?.let(ForgeItem::Commit))
    val items = if (look?.checks == SessionLook.ChecksShown.Hidden) all else all.startingWith { it.isRunning }
    return if (look == null) items else items.startingWith { it is ForgeItem.Pull && it.pull.isProblem }
}

/** Those that are so before the others, each in the order that they have. */
private fun <T> List<T>.startingWith(isFirst: (T) -> Boolean): List<T> =
    partition(isFirst).let { (first, others) -> first + others }

/** One of its pull requests has a problem, or a check of its branch or of a tag failed. */
private val RepoLine.hasProblem: Boolean
    get() = pulls.any { it.isProblem } || status?.commit?.isProblem == true || status?.tags.orEmpty().any { it.isProblem }

/** What hinders an open one. */
enum class PullProblem { Conflict, ChangesRequested, ChecksFailed }

/** The first of them. A failed check comes last, as the checks beside it say it too. */
val PullStatus.problem: PullProblem?
    get() = when {
        !isOpen -> null
        mergeable == "conflicting" -> PullProblem.Conflict
        review == "changes_requested" -> PullProblem.ChangesRequested
        checks.hasFailed -> PullProblem.ChecksFailed
        else -> null
    }

private val PullStatus.isProblem: Boolean get() = problem != null

/** Not on the default branch, whose failure is no session's. */
private val CommitStatus.isProblem: Boolean get() = !isOnDefaultBranch && checks.hasFailed

private val TagStatus.isProblem: Boolean get() = checks.hasFailed
