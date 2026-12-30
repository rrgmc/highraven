package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

enum class WorkKind(override val wire: String) : Named {
    Unknown("unknown"),

    /** A pull request cannot go on. */
    PullBlocked("pr_blocked"),
    ReadyToMerge("ready_to_merge"),

    /** It stopped, with work on a branch that has no pull request. */
    NotLanded("not_landed"),

    /** It stopped, every pull request is merged, and nothing is left open. */
    Merged("merged"),

    /** It stopped, and every check of the tag that it pushed last passed. */
    TagPassed("tag_passed"),

    /** It stopped, and pushed to the default branch without a pull request. */
    Pushed("pushed"),
}

enum class WorkReason(override val wire: String) : Named {
    None(""),
    ChecksFailed("checks_failed"),
    Conflict("conflict"),
    ChangesRequested("changes_requested"),

    /** The branch is pushed. */
    NoPull("no_pr"),
    NotPushed("not_pushed"),
}

/**
 * How a session's pull requests and branch stand, as the collector works it out (docs/protocol.md, "Work").
 * It is never a part of the session's status.
 */
data class WorkStatus(
    val kind: WorkKind = WorkKind.Unknown,
    val reason: WorkReason = WorkReason.None,
    /** The address of the pull request that it is about. */
    val pull: String = "",
    /** For [WorkKind.NotLanded] and [WorkKind.Pushed]. */
    val branch: String = "",
    /** The session stopped a while ago and left it so. Until then it may still see to it. */
    val isLeft: Boolean = false,
    /** For [WorkKind.TagPassed]. */
    val tag: String = "",
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("kind", JsonPrimitive(kind.wire))
        say("reason", reason.wire)
        say("pull", pull)
        say("branch", branch)
        say("left", isLeft)
        say("tag", tag)
    }

    companion object {
        fun fromJson(json: JsonObject) = WorkStatus(
            named<WorkKind>(json.text("kind")) ?: WorkKind.Unknown,
            named<WorkReason>(json.text("reason")) ?: WorkReason.None,
            json.text("pull"),
            json.text("branch"),
            json.flag("left"),
            json.text("tag"),
        )
    }
}
