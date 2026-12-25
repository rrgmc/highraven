package com.rangelreale.highraven.meaning

import java.time.Duration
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

/** What a session did for one prompt: from there until it rests, or until my next prompt. */
data class SessionTurn(
    val start: Instant,
    /** Null while it goes on. */
    val end: Instant? = null,
    /** As of its last change: "working" or "needs input" while it goes on. */
    val last: Activity,
    /** While it goes on: since when it is so, and how it spends that time, which is not counted yet. */
    val since: Instant,
    val spent: Spent,
    val worked: Long = 0,
    val waited: Long = 0,
    val waits: Int = 0,
    /** It began before the first entry, so its times say too little. */
    val isCut: Boolean = false,
    /** Oldest first, without the one that ended it. */
    val entries: List<Activity> = emptyList(),
) {
    val goesOn: Boolean get() = end == null

    /** Whether opening it shows more than it says by itself. */
    val canOpen: Boolean get() = entries.size > 1
}

/** The timeline of a session, read as turns: the same rules as src/ui/data/SessionTurns.cpp. */
data class SessionTurns(
    /** Oldest first. */
    val items: List<Item>,
    /** Oldest first, one after the other. */
    val spells: List<Spell>,
) {
    sealed interface Item {
        val time: Instant

        data class Turn(val turn: SessionTurn) : Item {
            override val time get() = turn.start
        }

        /** Something outside of any turn: a start, an end. */
        data class Moment(val entry: Activity, override val time: Instant) : Item
    }

    companion object {
        /** Of these entries of one session, newest first, as the collector gives them. */
        fun of(entries: List<Activity>): SessionTurns =
            TurnReader().apply { entries.asReversed().forEach(::read) }.let { SessionTurns(it.items, it.spells) }
    }
}

private class TurnReader {
    val items = mutableListOf<SessionTurns.Item>()
    val spells = mutableListOf<Spell>()

    /** The place of the last turn. */
    private var place = -1

    private var turn: SessionTurn?
        get() = (items.getOrNull(place) as? SessionTurns.Item.Turn)?.turn
        set(value) {
            if (value != null) items[place] = SessionTurns.Item.Turn(value)
        }

    private val open: SessionTurn? get() = turn?.takeIf { it.goesOn }

    fun read(entry: Activity) {
        val time = entry.time ?: return
        val last = turn
        when {
            entry.changesState || (entry.kind == ActivityKind.Stuck && open != null) -> change(entry, time)
            // Also what is told after its end.
            last != null -> turn = last.copy(entries = last.entries + entry)
            else -> items += SessionTurns.Item.Moment(entry, time)
        }
    }

    private fun change(entry: Activity, time: Instant) {
        val isFirst = spells.isEmpty()
        val spent = spentAfter(entry)
        open?.let { turn = it.counted(time) }
        spend(time, spent)

        val goesOn = entry.kind != ActivityKind.End && entry.state.isInTurn
        open?.let { if (!goesOn || entry.isMyPrompt) turn = it.copy(end = time) }
        if (goesOn) {
            if (open == null) {
                place = items.size
                val isCut = isFirst && entry.from?.isInTurn == true && !entry.isMyPrompt
                items += SessionTurns.Item.Turn(SessionTurn(time, last = entry, since = time, spent = spent, isCut = isCut))
            }
            open?.let {
                val beginsToWait = spent == Spent.Waiting && (it.entries.isEmpty() || it.spent != Spent.Waiting)
                turn = it.copy(
                    last = entry,
                    since = time,
                    spent = spent,
                    waits = it.waits + if (beginsToWait) 1 else 0,
                    entries = it.entries + entry,
                )
            }
        }
        if (entry.kind == ActivityKind.Start || entry.kind == ActivityKind.End) items += SessionTurns.Item.Moment(entry, time)
    }

    private fun SessionTurn.counted(until: Instant): SessionTurn {
        val seconds = Duration.between(since, until).seconds.coerceAtLeast(0)
        return when (spent) {
            Spent.Working -> copy(worked = worked + seconds)
            Spent.Waiting -> copy(waited = waited + seconds)
            Spent.Idle, Spent.Away -> this
        }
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
