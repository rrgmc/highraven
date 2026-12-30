package com.rangelreale.highraven.meaning

import java.time.Instant

/** How a session spends its time, as its timeline shows it. */
enum class Spent(val wire: String) {
    Working("working"),

    /** For me: a question, an approval or an error. */
    Waiting("waiting"),

    /** Also possibly stuck, and while only CI runs. */
    Idle("idle"),

    /** It was not open. */
    Away("away"),
    ;

    val isRest: Boolean get() = this == Idle || this == Away
}

/** A stretch of time that was spent in one way. */
data class Spell(
    val from: Instant,
    /** Null while it goes on. */
    val to: Instant?,
    val spent: Spent,
)

/** The timeline of a session, read as turns: the same rules as src/ui/data/SessionTurns.cpp. */
data class SessionTurns(
    /** Oldest first. */
    val turns: List<Turn>,
    /** The place in [turns] of each entry, newest first as they came. -1 before any turn. */
    val turnOf: List<Int>,
    /** Oldest first, one after the other. */
    val spells: List<Spell>,
) {
    /** What a session did for one prompt: from there until it rests, or until my next prompt. */
    data class Turn(
        val start: Instant,
        /** How often it waited for me. */
        val waits: Int = 0,
    )

    companion object {
        /** Of these entries of one session, newest first, as the collector gives them. */
        fun of(entries: List<Activity>): SessionTurns =
            TurnReader().apply { entries.asReversed().forEach(::read) }.let { SessionTurns(it.turns, it.turnOf.asReversed(), it.spells) }
    }
}

private class TurnReader {
    val turns = mutableListOf<SessionTurns.Turn>()

    /** Oldest first. */
    val turnOf = mutableListOf<Int>()
    val spells = mutableListOf<Spell>()

    /** The last turn goes on. */
    private var isOpen = false
    private var spent = Spent.Idle

    fun read(entry: Activity) {
        val time = entry.time
        if (time != null && (entry.changesState || (entry.kind == ActivityKind.Stuck && isOpen))) change(entry, time)
        // What is told after the end of a turn is of that turn too.
        turnOf += turns.lastIndex
    }

    private fun change(entry: Activity, time: Instant) {
        val now = spentAfter(entry)
        val goesOn = entry.kind != ActivityKind.End && entry.state.isInTurn
        val isNew = goesOn && (!isOpen || entry.isMyPrompt)
        if (isNew) turns += SessionTurns.Turn(time)
        isOpen = goesOn
        if (goesOn && now == Spent.Waiting && (isNew || spent != Spent.Waiting)) {
            turns[turns.lastIndex] = turns.last().run { copy(waits = waits + 1) }
        }
        spent = now
        spend(time, now)
    }

    private fun spend(time: Instant, spent: Spent) {
        val last = spells.lastOrNull()
        if (last?.spent == spent) return
        if (last != null) spells[spells.lastIndex] = last.copy(to = time)
        spells += Spell(time, null, spent)
    }
}

/** The turn goes on, or waits for me. */
private val SessionState.isInTurn: Boolean
    get() = when (this) {
        SessionState.Working, SessionState.Background, SessionState.NeedsInput, SessionState.Error -> true
        SessionState.Finished, SessionState.Idle, SessionState.Ended, SessionState.Unknown -> false
    }

/** As the collector counts it (docs/collector.md, "Working time"). */
private fun spentAfter(entry: Activity): Spent = when (entry.kind) {
    ActivityKind.Stuck -> Spent.Idle
    ActivityKind.End -> Spent.Away
    else -> when (entry.state) {
        SessionState.Working -> Spent.Working
        SessionState.Background -> if (entry.subagents > 0 || entry.background) Spent.Working else Spent.Idle
        SessionState.NeedsInput, SessionState.Error -> Spent.Waiting
        SessionState.Ended -> Spent.Away
        SessionState.Finished, SessionState.Idle, SessionState.Unknown -> Spent.Idle
    }
}

/** From the first to the last work or wait in [from] until [to], cut to it. */
fun List<Spell>.between(from: Instant, to: Instant): List<Spell> =
    filter { it.from < to && (it.to == null || it.to > from) }
        .map { it.copy(from = maxOf(it.from, from), to = it.to?.let { end -> minOf(end, to) }) }
        .dropWhile { it.spent.isRest }
        .dropLastWhile { it.spent.isRest }
