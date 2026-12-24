package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject

/** Which sessions a view shows (docs/design.md, "Panel settings"). Each field narrows the others. */
data class SessionFilter(
    val state: Field = Field(),
    /** The status, never the second one. */
    val status: Field = Field(),
    val project: Field = Field(),
    val machine: Field = Field(),
    val account: Field = Field(),
    /** By name, as each collector has its own; "" is Uncategorized. */
    val category: Field = Field(),
    val agent: Field = Field(),
    /** Since the session's last event; zero for any age. */
    val maxAge: Duration = Duration.ZERO,
) {
    /** The values of one field are alternatives, whatever their case. An exclusion always wins. */
    data class Field(
        /** Empty lets every value in. */
        val include: List<String> = emptyList(),
        val exclude: List<String> = emptyList(),
    ) {
        /** [names] are those that one value goes by. */
        fun matches(vararg names: String): Boolean {
            fun List<String>.hasOne() = any { value -> names.any { it.equals(value, ignoreCase = true) } }
            return !exclude.hasOne() && (include.isEmpty() || include.hasOne())
        }

        /** Whether it lets in nothing but these. */
        internal fun asksOnlyFor(vararg names: String): Boolean =
            include.isNotEmpty() && include.all { value -> names.any { it.equals(value, ignoreCase = true) } }

        internal fun toJson(): JsonObject = buildJsonObject {
            say("include", jsonTexts(include))
            say("exclude", jsonTexts(exclude))
        }
    }

    fun matches(session: Session, now: Instant): Boolean =
        matchesState(session) &&
            matchesStatus(session.status.kind) &&
            project.matches(session.project) &&
            machine.matches(session.machine) &&
            account.matches(session.account) &&
            category.matches(session.category.name) &&
            agent.matches(session.agent) &&
            (maxAge.isZero || Duration.between(session.lastEventAt.orOldest(), now) <= maxAge)

    private fun matchesState(session: Session): Boolean = when {
        // It is not in a list of only what needs me.
        session.isSetAside && state.asksOnlyFor(SessionState.NeedsInput.wire, SessionState.Error.wire) -> false
        // Ready and idle read as one, so a value of either takes both.
        session.state.asSeen == SessionState.Idle -> state.matches(SessionState.Idle.wire, SessionState.Ready.wire)
        else -> state.matches(session.state.wire)
    }

    /**
     * One that is set aside counts among those that need me where the filter asks for others too, so
     * that it stays in the lists that it was in.
     */
    private fun matchesStatus(kind: StatusKind): Boolean {
        if (status.matches(kind.wire)) return true
        val needsYou = StatusKind.NeedsYou.wire
        return kind == StatusKind.SetAside &&
            status.exclude.none { it.equals(kind.wire, ignoreCase = true) } &&
            !status.asksOnlyFor(needsYou) && status.matches(needsYou)
    }

    private val fields: Map<String, Field>
        get() = mapOf(
            "state" to state,
            "status" to status,
            "project" to project,
            "machine" to machine,
            "account" to account,
            "category" to category,
            "agent" to agent,
        )

    /** Over [stored], what was read, so that the keys that only a newer version knows are kept. */
    internal fun toJson(stored: JsonObject): JsonObject = buildJsonObject {
        for ((key, value) in stored) if (key !in fields && key != MAX_AGE) put(key, value)
        for ((key, field) in fields) if (field != Field()) put(key, field.toJson())
        say(MAX_AGE, maxAge.seconds)
    }

    companion object {
        private const val MAX_AGE = "max_age_seconds"

        fun fromJson(json: JsonObject): SessionFilter {
            fun field(key: String) = json.obj(key).let { Field(it.texts("include"), it.texts("exclude")) }
            return SessionFilter(
                field("state"),
                field("status"),
                field("project"),
                field("machine"),
                field("account"),
                field("category"),
                field("agent"),
                Duration.ofSeconds(json.long(MAX_AGE).coerceAtLeast(0)),
            )
        }
    }
}
