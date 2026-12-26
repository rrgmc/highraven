package com.rangelreale.highraven.meaning

import java.time.Duration
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** Whose move it is, in the order in which they are shown: what is mine to do first. */
enum class StatusKind(override val wire: String) : Named {
    /** It asks something, or its turn failed. */
    NeedsYou("needs_you"),

    /** It stopped, and its pull request cannot go on. */
    PullBlocked("pr_blocked"),
    ReadyToMerge("ready_to_merge"),

    /** A pull request that is a draft, or has no check that passed. */
    YourTurn("your_turn"),

    /** It stopped, with work on a branch that has no pull request. */
    NotLanded("not_landed"),

    /** It needs me, and I said that I see to it later. */
    SetAside("set_aside"),

    /** Every pull request is merged, and nothing is left open. */
    Merged("merged"),

    /** On a forge, or on a review. */
    Waiting("waiting"),
    Working("working"),
    Idle("idle"),
    Ended("ended"),
    Unknown("unknown"),
}

enum class StatusReason(override val wire: String) : Named {
    None(""),
    ChecksFailed("checks_failed"),
    Conflict("conflict"),
    ChangesRequested("changes_requested"),

    /** In the merge queue. */
    Queue("queue"),

    /** They run, or the session waits on them. */
    Checks("checks"),

    /** Nobody has approved it yet. */
    Review("review"),

    /** The forge has not worked out yet whether it can be merged. */
    Forge("forge"),

    /** Without checks, so that whether to merge is nobody's but mine to judge. */
    Open("open"),
    Draft("draft"),

    /** The branch is pushed. */
    NoPull("no_pr"),
    NotPushed("not_pushed"),
}

/** Whose move it is, and why (docs/protocol.md, "Status"). */
data class SessionStatus(
    val kind: StatusKind = StatusKind.Unknown,
    val reason: StatusReason = StatusReason.None,
    /** The address of the pull request that the reason is about. */
    val pull: String = "",
    /** For [StatusReason.NoPull] and [StatusReason.NotPushed]. */
    val branch: String = "",
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("kind", JsonPrimitive(kind.wire))
        say("reason", reason.wire)
        say("pull", pull)
        say("branch", branch)
    }

    companion object {
        fun fromJson(json: JsonObject) = SessionStatus(
            named<StatusKind>(json.text("kind")) ?: StatusKind.Unknown,
            named<StatusReason>(json.text("reason")) ?: StatusReason.None,
            json.text("pull"),
            json.text("branch"),
        )
    }
}

/**
 * Whether the session waits for a decision of mine (docs/milestones.md, "Depends on me, or not").
 * How its pull requests or branch stand never counts.
 */
val Session.dependsOnMe: Boolean
    get() = !isLeftOut && (isStuck && state != SessionState.Ended || status.kind == StatusKind.NeedsYou)

/** It still waits, and does not count as one that needs me until it asks something new. */
val Session.isSetAside: Boolean get() = status.kind == StatusKind.SetAside

/** Whether it needs me, and its collector knows how to set it aside. */
val Session.canBeSetAside: Boolean get() = wait.isNotEmpty() && dependsOnMe

/**
 * The status of a session whose collector says none, from its state and from what the forges say.
 * Without the minute after the work and the second status, which only a collector knows.
 */
internal fun statusOf(session: Session): SessionStatus = when (session.state) {
    SessionState.NeedsInput, SessionState.Error -> SessionStatus(StatusKind.NeedsYou)
    SessionState.Working -> SessionStatus(StatusKind.Working)
    SessionState.Unknown -> SessionStatus()
    SessionState.Background ->
        // A wait on CI alone is nobody's work: the forge's.
        if (session.subagents > 0 || session.background || session.waitPr.isEmpty()) {
            SessionStatus(StatusKind.Working)
        } else {
            val work = statusOfWork(session)
            when (work?.kind) {
                StatusKind.PullBlocked -> SessionStatus(StatusKind.Waiting, StatusReason.Checks, work.pull)
                null -> SessionStatus(StatusKind.Idle)
                else -> work
            }
        }
    SessionState.Ended -> statusOfWork(session) ?: SessionStatus(StatusKind.Ended)
    SessionState.Finished, SessionState.Idle -> statusOfWork(session) ?: SessionStatus(StatusKind.Idle)
}

/** What the forges say of a session that does nothing itself. */
private fun statusOfWork(session: Session): SessionStatus? {
    val pulls = session.forge.flatMap { it.pulls }
    // What is mine to do comes before what goes on by itself, and of two alike the first.
    val first = pulls.filter { it.isOpen }.map(::statusOf).minByOrNull {
        when (it.kind) {
            StatusKind.PullBlocked -> 0
            StatusKind.ReadyToMerge -> 1
            StatusKind.YourTurn -> 2
            else -> 3
        }
    }
    if (session.waitPr.isNotEmpty()) {
        // It armed the merge itself, and only a trouble can stop that.
        return first?.takeIf { it.kind == StatusKind.PullBlocked || it.kind == StatusKind.Waiting }
            ?: SessionStatus(StatusKind.Waiting, StatusReason.Checks, first?.pull.orEmpty())
    }
    if (first != null) return first
    notLanded(session)?.let { return it }
    val merged = pulls.find { it.state == "merged" } ?: return null
    val known = pulls.map { it.url }.toSet()
    val isAllKnown = pulls.all { it.state == "merged" || it.state == "closed" } && session.pulls.all { it.url in known }
    return if (isAllKnown) SessionStatus(StatusKind.Merged, pull = merged.url) else null
}

/** Where one open pull request stands. */
private fun statusOf(pull: PullStatus): SessionStatus {
    fun being(kind: StatusKind, reason: StatusReason = StatusReason.None) = SessionStatus(kind, reason, pull.url)
    val checks = pull.checks ?: Checks()
    return when {
        // A queue takes only what can be merged, so a check that failed there was not required.
        pull.mergeQueue > 0 -> being(StatusKind.Waiting, StatusReason.Queue)
        checks.failed > 0 -> being(StatusKind.PullBlocked, StatusReason.ChecksFailed)
        pull.mergeable == "conflicting" -> being(StatusKind.PullBlocked, StatusReason.Conflict)
        pull.review == "changes_requested" -> being(StatusKind.PullBlocked, StatusReason.ChangesRequested)
        checks.running > 0 || checks.queued > 0 -> being(StatusKind.Waiting, StatusReason.Checks)
        pull.isDraft -> being(StatusKind.YourTurn, StatusReason.Draft)
        pull.review == "review_required" -> being(StatusKind.Waiting, StatusReason.Review)
        // Right after a push there are none yet, so without any it is never called ready.
        pull.mayGetChecks -> being(StatusKind.Waiting, StatusReason.Checks)
        checks.passed == 0 -> being(StatusKind.YourTurn, StatusReason.Open)
        pull.mergeable != "mergeable" -> being(StatusKind.Waiting, StatusReason.Forge)
        else -> being(StatusKind.ReadyToMerge)
    }
}

/** Work that no pull request has: on a branch of its own that the session worked in. */
private fun notLanded(session: Session): SessionStatus? {
    session.repos.forEachIndexed { index, repo ->
        // The forge speaks of a commit only when no pull request covers it.
        val commit = session.forge.find { it.dir == repo.dir && it.repo == repo.repo }?.commit
        val isNotPushed = commit?.status == "not_pushed"
        val counts = commit != null && !commit.isOnDefaultBranch && commit.status != "no_access" &&
            repo.branch.isNotEmpty() &&
            // A worktree is made for work. Any other checkout may only have been read.
            (repo.isWorktree || isWorkedIn(session, index)) &&
            // A branch that was only made, such as by a worktree for a question, holds no work.
            (isNotPushed || repo.headSha != repo.firstSha)
        if (counts) {
            val reason = if (isNotPushed) StatusReason.NotPushed else StatusReason.NoPull
            return SessionStatus(StatusKind.NotLanded, reason, branch = repo.branch)
        }
    }
    return null
}

/**
 * Whether the session works in that one of its repositories: since its last prompt, or else last of
 * all, which is the first one.
 */
internal fun isWorkedIn(session: Session, repo: Int): Boolean =
    repo == 0 || (session.lastPromptAt != null &&
        session.repos[repo].touchedAt.orOldest() + TouchAgain > session.lastPromptAt)

/** Whether it edited a file or committed there since its last prompt. Never when that is not known. */
internal fun isChangedIn(session: Session, repo: Int): Boolean {
    val changedAt = session.repos[repo].changedAt ?: return false
    return session.lastPromptAt != null && changedAt + TouchAgain > session.lastPromptAt
}

/** A touch is told again only after this long, so the last one can be up to this much later. */
private val TouchAgain = Duration.ofMinutes(10)
