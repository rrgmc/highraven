package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.notices.NoticeText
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
     * Newest first: what happened, below the heading of its day. A line stands above what I had seen
     * by [look], which is null when I never looked. The same rules as src/ui/data/TimelineModel.cpp.
     */
    fun rows(zone: ZoneId, look: Instant? = null): List<Row> {
        val read = SessionTurns.of(entries)
        // A clock that was set back can bring a day twice.
        val happened = entryRows(read, zone, look).sortedByDescending { it.time }.groupBy { it.time.dayIn(zone) }
        val turns = read.turns.groupBy { it.start.dayIn(zone) }
        val days = (happened.keys + turns.keys).sortedDescending()
        // The rest, from here on.
        var isSeen = look == null
        return buildList {
            days.forEachIndexed { at, day ->
                val its = happened[day].orEmpty()
                fun addLook(row: Row.Entry?) {
                    if (isSeen || look == null || row == null || row.time > look) return
                    isSeen = true
                    if (any { it is Row.Entry }) add(Row.Look)
                }
                addLook(its.firstOrNull())
                add(
                    Row.Day(
                        day,
                        "d:$day",
                        read.spells.between(day.atStartOfDay(zone).toInstant(), day.plusDays(1).atStartOfDay(zone).toInstant()),
                        // A day also has a heading when it has only turns that say nothing.
                        turns = turns[day].orEmpty().size,
                        waits = turns[day].orEmpty().sumOf { it.waits },
                        isPartial = more.isNotEmpty() && at == days.lastIndex,
                        isFirst = at == 0,
                    ),
                )
                for (row in its) {
                    addLook(row)
                    add(row)
                }
            }
        }
    }

    private fun entryRows(read: SessionTurns, zone: ZoneId, look: Instant?): List<Row.Entry> {
        val rows = mutableListOf<Row.Entry>()
        // The turn whose summary is there.
        var summed: Int? = null
        tellingOf(entries).forEachIndexed { at, told ->
            val entry = entries[at]
            if (!told.isTold) return@forEachIndexed
            if (entry.kind == ActivityKind.Summary) {
                // The newest one of a turn says what the ones before it said.
                if (summed == read.turnOf[at]) return@forEachIndexed
                summed = read.turnOf[at]
            }
            val newer = rows.lastOrNull()
            val time = entry.time.orOldest()
            val isOneLine = newer != null && entry.kind == ActivityKind.Steps && newer.entry.kind == ActivityKind.Steps &&
                newer.time.dayIn(zone) == time.dayIn(zone) && (look == null || (newer.time <= look) == (time <= look))
            if (isOneLine) {
                rows[rows.lastIndex] = newer.copy(entry = newer.entry.copy(steps = entry.steps + newer.entry.steps))
            } else {
                rows += Row.Entry(entry, told.waited)
            }
        }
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

        /** Something that happened. Steps that were finished one after the other are one. */
        data class Entry(
            val entry: Activity,
            /** As [Telling] has it. */
            val waited: Long?,
        ) : Row {
            override val key: String get() = "e:" + entry.cursor
            internal val time: Instant get() = entry.time.orOldest()
        }

        /** All above it is new since I last looked. */
        data object Look : Row {
            override val key: String get() = "look"
        }
    }
}

private fun Instant.dayIn(zone: ZoneId): LocalDate = atZone(zone).toLocalDate()

/** A longer rest is cut out of the strip of a day. */
internal val LONG_REST: Duration = Duration.ofMinutes(5)

val Activity.changesState: Boolean
    get() = kind == ActivityKind.State || kind == ActivityKind.Start || kind == ActivityKind.End

/** Its line in the timeline: "Asked: Which one?", or the summary itself. */
fun timelineText(entry: Activity, zone: ZoneId): String = when (entry.kind) {
    ActivityKind.State -> Texts.state(entry)
    ActivityKind.Summary -> entry.summary
    ActivityKind.Notice ->
        listOf(NoticeText.state(entry.detail, entry.reason), Texts.reason(entry.status)).filter { it.isNotEmpty() }.joinToString(": ")
    else -> Texts.activity(entry, zone)
}.simplified()

private val Whitespace = Regex("\\s+")

/** As one line. The bullets of a summary keep its lines apart. */
internal fun String.simplified() = trim().replace(Whitespace, " ")
