package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

/** A session's timeline as far as it was loaded, newest first. */
data class Timeline(
    val entries: List<Activity> = emptyList(),
    /** The `before` of the page after the last one here; empty when there is none. */
    val more: String = "",
    /** Of the newest page. */
    val history: SessionHistory = SessionHistory(),
) {
    /**
     * The newest page, asked for again. What is older than its last entry stays, when the two still
     * meet. What was there and is not in the page is gone: a late event writes the entries anew.
     */
    fun withNewest(newest: SessionHistory): Timeline {
        val fresh = newest.page.entries.distinctBy { it.cursor }
        val meets = if (newest.page.more.isEmpty() || fresh.isEmpty()) -1 else entries.indexOfLast { it.cursor == fresh.last().cursor }
        val older = if (meets < 0) emptyList() else entries.drop(meets + 1)
        return Timeline(fresh + older, if (older.isEmpty()) newest.page.more else more, newest)
    }

    /** The page that [more] asked for. */
    fun withOlder(older: SessionHistory): Timeline {
        val cursors = entries.map { it.cursor }.toSet()
        return copy(
            entries = entries + older.page.entries.distinctBy { it.cursor }.filter { it.cursor !in cursors },
            more = older.page.more,
            history = history.copy(
                page = history.page.copy(logStart = older.page.logStart ?: history.page.logStart),
                isStartCut = older.isStartCut,
            ),
        )
    }

    /** The log begins after the session did, and everything that it has is here. */
    val isCut: Boolean get() = more.isEmpty() && history.isStartCut

    /**
     * Newest first: a row for each turn, which opens into its entries when its key is in [open]. A
     * line stands above what I had seen by [look], which is null when I never looked.
     */
    fun rows(zone: ZoneId, open: Set<String> = emptySet(), look: Instant? = null): List<Row> {
        val read = SessionTurns.of(entries)
        val isComplete = more.isEmpty()
        val days = mutableSetOf<LocalDate>()
        val rows = mutableListOf<Row>()
        // The place of the last one.
        var heading = -1
        // The rest, from here on.
        var isSeen = false
        for (at in read.items.indices.reversed()) {
            val item = read.items[at]
            // It belongs to a turn whose beginning is not loaded yet.
            if (!isComplete && item is SessionTurns.Item.Moment && !item.entry.changesState) continue
            // A turn that went on after the look is new as a whole.
            if (look != null && !isSeen && item.newest <= look) {
                isSeen = true
                if (rows.isNotEmpty()) rows += Row.Look
            }
            val day = item.time.atZone(zone).toLocalDate()
            if ((rows.getOrNull(heading) as? Row.Day)?.day != day) {
                // A clock that was set back can bring a day twice.
                val key = if (days.add(day)) "d:$day" else "d:$day ${item.cursor}"
                val spells = read.spells.between(day.atStartOfDay(zone).toInstant(), day.plusDays(1).atStartOfDay(zone).toInstant())
                rows += Row.Day(day, key, spells, isFirst = heading < 0)
                heading = rows.lastIndex
            }
            when (item) {
                is SessionTurns.Item.Moment -> rows += Row.Moment(item.entry)
                is SessionTurns.Item.Turn -> {
                    val turn = item.turn
                    val its = rows[heading] as Row.Day
                    rows[heading] = its.copy(turns = its.turns + 1, waits = its.waits + turn.waits)
                    val row = Row.Turn(turn, linesOf(turn, zone), isOpen = turn.canOpen && "t:${item.cursor}" in open)
                    rows += row
                    if (row.isOpen) rows += entryRows(turn)
                    // Of two turns with nothing between them.
                    val rested = (read.items.getOrNull(at - 1) as? SessionTurns.Item.Turn)?.turn?.end ?: continue
                    val rest = Duration.between(rested, turn.start)
                    if (rest >= LONG_REST) rows += Row.Idle(rest.seconds, "i:${item.cursor}")
                }
            }
        }
        if (!isComplete && heading >= 0) rows[heading] = (rows[heading] as Row.Day).copy(isPartial = true)
        return rows
    }

    sealed interface Row {
        /** The same for as long as the row stands for the same thing, and no other row has it. */
        val key: String

        /** The heading of a day, with how the session spent it. */
        data class Day(
            val day: LocalDate,
            override val key: String,
            val spells: List<Spell>,
            val turns: Int = 0,
            val waits: Int = 0,
            /** More of it can be loaded. */
            val isPartial: Boolean = false,
            /** The newest one explains the colors. */
            val isFirst: Boolean = false,
        ) : Row {
            val goesOn: Boolean get() = spells.lastOrNull()?.let { it.to == null } == true

            /** The same, with one that goes on until [now], or until the end of the day. */
            fun spellsUntil(now: Instant, zone: ZoneId): List<Spell> {
                val last = spells.lastOrNull()?.takeIf { it.to == null } ?: return spells
                val end = minOf(now, day.plusDays(1).atStartOfDay(zone).toInstant())
                // The clock of the session's computer can be ahead.
                return spells.dropLast(1) + last.copy(to = maxOf(last.from, end))
            }
        }

        /** One turn, with what happened in it. */
        data class Turn(val turn: SessionTurn, val lines: List<TimelineLine>, val isOpen: Boolean) : Row {
            override val key: String get() = "t:" + turn.entries.first().cursor
        }

        /** One entry of the turn above, which is open. */
        data class Entry(
            val entry: Activity,
            /** How many seconds that state lasted. Null while it goes on, and for what is no state. */
            val lasted: Long?,
        ) : Row {
            override val key: String get() = "e:" + entry.cursor
        }

        /** A long rest between two turns. */
        data class Idle(val seconds: Long, override val key: String) : Row

        /** All above it is new since I last looked. */
        data object Look : Row {
            override val key: String get() = "look"
        }

        /** Something outside of any turn: a start, an end. */
        data class Moment(val entry: Activity) : Row {
            override val key: String get() = "m:" + entry.cursor
        }
    }
}

/** A shorter rest shows only as the time between two turns. */
internal val LONG_REST: Duration = Duration.ofMinutes(5)

private val SessionTurns.Item.cursor: String
    get() = when (this) {
        is SessionTurns.Item.Turn -> turn.entries.first().cursor
        is SessionTurns.Item.Moment -> entry.cursor
    }

/** When the last of it happened, its end too. */
private val SessionTurns.Item.newest: Instant
    get() = when (this) {
        is SessionTurns.Item.Turn -> maxOf(turn.entries.last().time.orOldest(), turn.end.orOldest())
        is SessionTurns.Item.Moment -> entry.time.orOldest()
    }

private fun entryRows(turn: SessionTurn): List<Timeline.Row.Entry> = turn.entries.mapIndexed { at, entry ->
    val until = turn.entries.drop(at + 1).find { it.kind == ActivityKind.State }?.time ?: turn.end
    val isOver = entry.kind == ActivityKind.State && until != null
    Timeline.Row.Entry(entry, if (isOver) Duration.between(entry.time, until).seconds.coerceAtLeast(0) else null)
}

val Activity.changesState: Boolean
    get() = kind == ActivityKind.State || kind == ActivityKind.Start || kind == ActivityKind.End

/** What it says besides its heading: a summary, a question, or what a notice was about. */
val Activity.longText: String get() = summary.simplified().ifEmpty { Texts.asked(reason, question).ifEmpty { Texts.reason(status) } }

/**
 * The same in the timeline, where a question and a failure are in the heads of their own entries. What a
 * detail says is all in its head.
 */
val Activity.moreInTimeline: String
    get() = when (kind) {
        ActivityKind.Need, ActivityKind.Steps, ActivityKind.Pull, ActivityKind.Tag, ActivityKind.Compact -> ""
        else -> if (question.isEmpty() && reason.isEmpty() && failure == null) longText else ""
    }
