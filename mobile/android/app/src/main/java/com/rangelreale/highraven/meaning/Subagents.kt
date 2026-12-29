package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject

/** One that a session started. What is not known is empty (docs/protocol.md, "Details"). */
data class SubagentRun(
    val id: String,
    /** "Explore" */
    val type: String = "",
    /** What it was started for, in a few words. */
    val task: String = "",
    /** The subagent that started it. Empty for the session itself. */
    val parent: String = "",
    val effort: String = "",
    val startedAt: Instant? = null,
    /** Null while it runs. */
    val endedAt: Instant? = null,
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("id", id)
        say("type", type)
        say("task", task)
        say("parent", parent)
        say("effort", effort)
        say("started_at", startedAt)
        say("ended_at", endedAt)
    }

    companion object {
        fun fromJson(json: JsonObject) = SubagentRun(
            json.text("id"),
            json.text("type"),
            json.text("task"),
            json.text("parent"),
            json.text("effort"),
            json.time("started_at"),
            json.time("ended_at"),
        )
    }
}

/** Until when the agent's service keeps the session's context, and what a prompt after that writes again. */
data class ContextCache(
    val until: Instant,
    /** 0 when not known. */
    val tokens: Long = 0,
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("until", until)
        say("tokens", tokens)
    }

    companion object {
        /** Null without the time. */
        fun fromJson(json: JsonObject): ContextCache? = json.time("until")?.let { ContextCache(it, json.long("tokens").coerceAtLeast(0)) }
    }
}

/** The subagents of a session, as its details list them: the desktop's rules (src/ui/data/Subagents.cpp). */
data class Subagents(
    /** Each under the one that started it, in the order of their starts. One whose parent is not listed any more stands by itself. */
    val lines: List<Line>,
    /** How many run too, of which nothing else is known. */
    val others: Int,
) {
    data class Line(
        /** Its task, or its type when that is not known. */
        val name: String,
        /** What else is known of it: "Explore · medium · 12 min". */
        val about: String,
        /** How many subagents are above it. */
        val depth: Int,
        /** It waits for my answer. */
        val asks: Boolean,
        val isOver: Boolean,
    )

    companion object {
        /** How long one that ended stays. */
        private val Stays = Duration.ofMinutes(5)

        fun of(session: Session, now: Instant): Subagents {
            val runs = session.subagentRuns.filter { it.endedAt == null || Duration.between(it.endedAt, now) <= Stays }
            val lines = buildList {
                fun place(run: SubagentRun, depth: Int) {
                    add(lineOf(run, depth, session, now))
                    runs.filter { it.parent == run.id && it.id != run.id }.forEach { place(it, depth + 1) }
                }
                val listed = runs.mapTo(HashSet()) { it.id }
                runs.filter { it.parent.isEmpty() || it.parent !in listed }.forEach { place(it, 0) }
            }
            return Subagents(lines, (session.subagents - lines.count { !it.isOver }).coerceAtLeast(0))
        }

        private fun lineOf(run: SubagentRun, depth: Int, session: Session, now: Instant) = Line(
            name = run.task.ifEmpty { run.type }.ifEmpty { "Subagent" },
            about = listOfNotNull(
                run.type.takeIf { run.task.isNotEmpty() },
                run.effort,
                run.startedAt?.let { Texts.duration(Duration.between(it, run.endedAt ?: maxOf(now, it)).seconds) },
            ).filter { it.isNotEmpty() }.joinToString(" · "),
            depth = depth,
            asks = run.endedAt == null && session.needs?.subagentId == run.id,
            isOver = run.endedAt != null,
        )
    }
}
