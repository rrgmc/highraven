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

    /** It stopped, says that nothing is left to do, and offers to be archived in its own app. */
    ReadyToArchive("ready_to_archive"),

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

/** Whether it needs me, for something that the collector can set aside. */
val Session.canBeSetAside: Boolean get() = wait.isNotEmpty() && dependsOnMe

/** The status of a session whose own is missing, or of a kind that is not known here. */
internal fun statusOf(state: SessionState): StatusKind = when (state) {
    SessionState.NeedsInput, SessionState.Error -> StatusKind.NeedsYou
    SessionState.Working, SessionState.Background -> StatusKind.Working
    SessionState.Finished, SessionState.Idle -> StatusKind.Idle
    SessionState.Ended -> StatusKind.Ended
    SessionState.Unknown -> StatusKind.Unknown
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
