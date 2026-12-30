package com.rangelreale.highraven.meaning

import java.time.Duration
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** What a session is doing now, in the order in which the groups are shown: what needs me first. */
enum class StatusKind(override val wire: String) : Named {
    /** It asked something, and stopped for me. */
    NeedsYou("needs_you"),

    /** Its turn ended with an error. */
    Failed("failed"),

    /** A turn is running. */
    Working("working"),

    /** Its turn ended, and its own tasks or subagents go on. */
    Background("background"),

    /** Its turn ended, and it waits only for CI. */
    Waiting("waiting"),

    /** Its turn ended, and it asked nothing. */
    Finished("finished"),

    /** Open, with no turn yet. */
    Idle("idle"),

    /** It needs me, and I said that I see to it later. */
    SetAside("set_aside"),
    Ended("ended"),
    Unknown("unknown"),
}

/** Never how a pull request stands: that is [WorkStatus] (docs/protocol.md, "Status"). */
data class SessionStatus(val kind: StatusKind = StatusKind.Unknown) {
    fun toJson(): JsonObject = buildJsonObject { put("kind", JsonPrimitive(kind.wire)) }

    companion object {
        fun fromJson(json: JsonObject) = SessionStatus(named<StatusKind>(json.text("kind")) ?: StatusKind.Unknown)
    }
}

/**
 * Whether the session waits for a decision of mine (docs/milestones.md, "Depends on me, or not").
 * How its pull requests or branch stand never counts.
 */
val Session.dependsOnMe: Boolean
    get() = !isLeftOut &&
        (isStuck && state != SessionState.Ended || status.kind == StatusKind.NeedsYou || status.kind == StatusKind.Failed)

/**
 * What the badge beside a finished session says of its work: [WorkKind.ReadyToMerge] once it left it so, or
 * how it landed: [WorkKind.Merged], with all its pull requests merged and none open, [WorkKind.TagPassed] or
 * [WorkKind.Pushed]. Null for any other. It tells these from a session that finished only for now, as the status is "Finished" for all.
 */
val Session.workBadge: WorkKind?
    get() = work?.takeIf { status.kind == StatusKind.Finished && it.isLeft }?.kind
        ?.takeIf { it in setOf(WorkKind.ReadyToMerge, WorkKind.Merged, WorkKind.TagPassed, WorkKind.Pushed) }

/** It still waits, and does not count as one that needs me until it asks something new. */
val Session.isSetAside: Boolean get() = status.kind == StatusKind.SetAside

/** Whether it needs me, for something that the collector can set aside. */
val Session.canBeSetAside: Boolean get() = wait.isNotEmpty() && dependsOnMe

/** The status of a session whose own is missing, or of a kind that is not known here. */
internal fun statusOf(session: Session): StatusKind = when (session.state) {
    SessionState.NeedsInput -> StatusKind.NeedsYou
    SessionState.Error -> StatusKind.Failed
    SessionState.Working -> StatusKind.Working
    SessionState.Background ->
        if (session.subagents == 0 && !session.background && session.waitPr.isNotEmpty()) StatusKind.Waiting else StatusKind.Background
    SessionState.Finished -> StatusKind.Finished
    SessionState.Idle -> StatusKind.Idle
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
