package com.rangelreale.highraven.meaning

import java.time.Duration

/** Whether an entry tells something, or only that a state changed or what another entry says too. */
data class Telling(
    val isTold: Boolean = false,
    /** Of a question: how many seconds until it was answered. Null when that is not known or not over. */
    val waited: Long? = null,
)

/**
 * For each of these entries, newest first, of one session or of many: the same rules as
 * src/ui/data/TellingEntries.cpp. A state that waits for me is told only where no question or
 * failure explains it.
 */
fun tellingOf(entries: List<Activity>): List<Telling> {
    /** A session that waits for me, and the entry that says so. */
    class Wait(var at: Int, val state: SessionState, var isExplained: Boolean = false)

    val told = MutableList(entries.size) { Telling() }
    val waits = HashMap<String, Wait>()
    for (at in entries.indices.reversed()) {
        val entry = entries[at]
        val wait = waits[entry.sessionId]
        fun end() {
            if (wait == null || wait.state != SessionState.NeedsInput) return
            val waited = Duration.between(entries[wait.at].time.orOldest(), entry.time.orOldest()).seconds
            told[wait.at] = told[wait.at].copy(waited = waited)
        }
        when (entry.kind) {
            ActivityKind.Start, ActivityKind.End -> {
                told[at] = Telling(true)
                end()
                waits -= entry.sessionId
            }
            ActivityKind.State -> {
                // A filter can leave out what came in between, and then the end of the wait too.
                val goesOnFromIt = wait != null && (entry.from == null || entry.from == wait.state)
                if (goesOnFromIt && entry.state == wait?.state) continue
                if (goesOnFromIt) end()
                waits -= entry.sessionId
                if (entry.state == SessionState.NeedsInput || entry.state == SessionState.Error) {
                    told[at] = Telling(true)
                    waits[entry.sessionId] = Wait(at, entry.state)
                }
            }
            ActivityKind.Need -> {
                told[at] = Telling(true)
                if (wait == null) continue
                if (wait.isExplained) end() else told[wait.at] = told[wait.at].copy(isTold = false)
                wait.at = at
                wait.isExplained = true
            }
            ActivityKind.Notice -> told[at] = Telling(entry.detail !in SaidByTheSession)
            else -> told[at] = Telling(true)
        }
    }
    return told
}

/** The notices of what the entries of the session say themselves. */
private val SaidByTheSession = setOf("needs_input", "may_need_input", "error", "stuck", "turn_finished")
