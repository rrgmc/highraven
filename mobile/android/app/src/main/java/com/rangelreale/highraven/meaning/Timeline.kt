package com.rangelreale.highraven.meaning

import java.time.Duration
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
    /** The newest page, asked for again: what was loaded before stays, when the two still meet. */
    fun withNewest(newest: SessionHistory): Timeline {
        val fresh = newest.page.entries.distinctBy { it.cursor }
        val cursors = fresh.map { it.cursor }.toSet()
        // Pages follow each other, so what is older than their first common entry is known already.
        val meets = entries.indexOfFirst { it.cursor in cursors }
        if (meets < 0) return Timeline(fresh, newest.page.more, newest)
        val older = entries.drop(meets).filter { it.cursor !in cursors }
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

    fun rows(zone: ZoneId): List<Row> = buildList {
        val days = mutableSetOf<LocalDate>()
        var day: LocalDate? = null
        // The newest is first, so what came after an entry is before it here.
        var end: Activity? = null
        for (entry in entries) {
            val its = entry.time?.atZone(zone)?.toLocalDate()
            if (its != null && its != day) {
                day = its
                // A clock that was set back can bring a day twice.
                add(Row.Day(its, if (days.add(its)) "d:$its" else "d:$its ${entry.cursor}"))
            }
            val until = end?.time
            val lasted = if (entry.kind == ActivityKind.State && until != null && entry.time != null) {
                Duration.between(entry.time, until).seconds.coerceAtLeast(0)
            } else {
                null
            }
            add(Row.Entry(entry, lasted))
            if (entry.changesState) end = entry
        }
    }

    sealed interface Row {
        /** The same for as long as the row stands for the same thing, and no other row has it. */
        val key: String

        data class Day(val day: LocalDate, override val key: String) : Row
        data class Entry(
            val entry: Activity,
            /** How many seconds that state lasted. Null while it goes on, and for what is no state. */
            val lasted: Long?,
        ) : Row {
            override val key: String get() = "e:" + entry.cursor
        }
    }
}

val Activity.changesState: Boolean
    get() = kind == ActivityKind.State || kind == ActivityKind.Start || kind == ActivityKind.End

/** What it says besides its heading: a summary, a question, or what a notice was about. */
val Activity.longText: String get() = summary.ifEmpty { Texts.asked(reason, question).ifEmpty { Texts.reason(status) } }
