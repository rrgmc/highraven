package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject

/** The settings of a view of the activity or of the notifications, in the format of the desktop's panels. */
data class FeedSettings(
    val filter: SessionFilter = SessionFilter(),
    /** What a line says beside the project. */
    val columns: List<GroupLevel> = emptyList(),
    /** As it was read. What only a newer version knows of it is written back. */
    val stored: JsonObject = NoJson,
) {
    fun withColumn(level: GroupLevel, isShown: Boolean) =
        copy(columns = COLUMNS.filter { if (it == level) isShown else it in columns })

    fun toJson(): JsonObject {
        val before = fromJson(stored)
        val written = buildJsonObject {
            val merged = filter.toJson(stored.obj("filter"))
            if (merged.isNotEmpty()) put("filter", merged)
            // What was not changed stays as a newer version wrote it, with the names that are not known here.
            val kept = stored["columns"]?.takeIf { columns == before.columns }
            if (kept != null) put("columns", kept) else say("columns", jsonTexts(columns.map { it.wire }))
        }
        return JsonObject(stored - setOf("filter", "columns") + written)
    }

    companion object {
        /** Those that a form offers, in its order. */
        val COLUMNS = listOf(GroupLevel.Machine, GroupLevel.Account)

        fun fromJson(json: JsonObject) = FeedSettings(
            SessionFilter.fromJson(json.obj("filter")),
            json.texts("columns").mapNotNull { named<GroupLevel>(it) }.distinct(),
            json,
        )
    }
}

/** What a view asks the collector for, which applies the filter: a page is no use when half of it goes. */
data class FeedQuery(val filter: SessionFilter = SessionFilter(), val onlyNotices: Boolean = false) {
    /** As the desktop sends it, without what says nothing. */
    val parameters: Map<String, String>
        get() = buildMap {
            if (filter != SessionFilter()) put("filter", filter.toJson(NoJson).toString())
            if (onlyNotices) put("kind", ActivityKind.Notice.wire)
        }
}

/** What happened in all sessions, as far as it was loaded, newest first. */
data class Feed(
    val entries: List<Activity> = emptyList(),
    /** The `before` of the page after the last one here; empty when there is none. */
    val more: String = "",
    /** The log has nothing older. Null when nothing was deleted from it yet. */
    val logStart: Instant? = null,
) {
    /** It holds as much as it may, so nothing older is loaded. */
    val isFull: Boolean get() = entries.size >= MOST

    /**
     * The newest page, asked for again. What is older than its last entry stays when it is known how
     * the two go together, and unless it is [cut]. What was there and is not in the page is gone: a late event
     * writes the entries of its session anew.
     */
    fun withNewest(page: ActivityPage, cut: Boolean = false): Feed {
        val fresh = page.entries.distinctBy { it.cursor }
        val meets = if (cut || page.more.isEmpty() || fresh.isEmpty()) -1 else entries.indexOfLast { it.cursor == fresh.last().cursor }
        val older = if (meets < 0) emptyList() else entries.drop(meets + 1)
        return Feed(fresh + older, if (older.isEmpty()) page.more else more, page.logStart).bounded()
    }

    /** The page that [more] asked for. */
    fun withOlder(page: ActivityPage): Feed {
        val cursors = entries.mapTo(HashSet()) { it.cursor }
        return Feed(entries + page.entries.filter { cursors.add(it.cursor) }, page.more, page.logStart ?: logStart).bounded()
    }

    private fun bounded() = if (entries.size <= MOST) this else entries.take(MOST).let { copy(entries = it, more = it.last().cursor) }

    fun rows(zone: ZoneId, onlyNotices: Boolean): List<Row> = buildList {
        val turns = turnsOf(entries)
        val days = mutableSetOf<LocalDate>()
        var day: LocalDate? = null
        entries.forEachIndexed { at, entry ->
            // A collector from before notices could be asked for alone gives everything.
            if (turns[at].isOver || (onlyNotices && entry.kind != ActivityKind.Notice)) return@forEachIndexed
            val its = entry.time?.atZone(zone)?.toLocalDate()
            if (its != null && its != day) {
                day = its
                // Another zone's clock change cannot bring a day twice, but two entries out of order can.
                add(Row.Day(its, if (days.add(its)) "d:$its" else "d:$its ${entry.cursor}"))
            }
            add(Row.Entry(entry, turns[at].worked))
        }
    }

    sealed interface Row {
        /** The same for as long as the row stands for the same thing, and no other row has it. */
        val key: String

        data class Day(val day: LocalDate, override val key: String) : Row
        data class Entry(
            val entry: Activity,
            /** How many seconds the session had worked until this ended that. Null when that is not known. */
            val worked: Long?,
        ) : Row {
            override val key: String get() = "e:" + entry.cursor
        }
    }

    companion object {
        /** More than anyone scrolls through, and still little for a phone's memory. */
        const val MOST = 3000
    }
}

private class Turn {
    /** A later entry says how this spell of work went on. */
    var isOver = false

    /** Of the spell that this entry ended. */
    var worked: Long? = null
}

/**
 * For each entry how it belongs to its session's spells of work, as on the desktop. A filter can
 * leave entries out, so one ends a spell only when it says itself that the session was working.
 */
private fun turnsOf(entries: List<Activity>): List<Turn> {
    class Spell(
        /** Its newest "working" entry. */
        var last: Int,
        var since: Instant,
        /** Silence is no work. */
        var stuckAt: Instant? = null,
    )

    val turns = List(entries.size) { Turn() }
    val spells = HashMap<String, Spell>()
    for (at in entries.indices.reversed()) {
        val entry = entries[at]
        val time = entry.time.orOldest()
        val spell = spells[entry.sessionId]
        if (entry.kind == ActivityKind.Stuck) spell?.stuckAt = time
        if (!entry.changesState) continue
        val goesOn = spell != null && (entry.kind == ActivityKind.End || entry.from == SessionState.Working)
        if (spell != null && goesOn) {
            turns[spell.last].isOver = true
            spell.stuckAt?.let { spell.since += Duration.between(it, time) }
            spell.stuckAt = null
        }
        if (entry.kind == ActivityKind.State && entry.state == SessionState.Working) {
            if (spell != null && goesOn) spell.last = at else spells[entry.sessionId] = Spell(at, time)
            continue
        }
        if (spell != null && goesOn) turns[at].worked = Duration.between(spell.since, time).seconds
        spells -= entry.sessionId
    }
    return turns
}

/** What asks for me. Only this is in a badge, so that it stands out. */
val Activity.isForMe: Boolean
    get() = kind == ActivityKind.Stuck ||
        (kind == ActivityKind.State && (state == SessionState.NeedsInput || state == SessionState.Error))

/** The same among the notifications, where each would be one. */
fun isNoticeForMe(kind: String): Boolean = when (kind) {
    "needs_input", "may_need_input", "stuck", "error", "ci_failed", "pr_blocked", "ready_to_merge" -> true
    else -> false
}

/** It has the same rows as [before], and at most more after them. */
fun List<Feed.Row>.goesOnFrom(before: List<Feed.Row>): Boolean =
    size >= before.size && before.indices.all { this[it].key == before[it].key }

/**
 * Where to go on reading when the row at [first] of [before] is gone: its next one that is still
 * there, or the end. Null when the row itself is still there.
 */
fun placeIn(before: List<Feed.Row>, after: List<Feed.Row>, first: Int): Int? {
    if (first !in before.indices || after.isEmpty()) return null
    val places = HashMap<String, Int>()
    after.forEachIndexed { at, row -> places[row.key] = at }
    if (before[first].key in places) return null
    return (first + 1..before.lastIndex).firstNotNullOfOrNull { places[before[it].key] } ?: after.lastIndex
}
