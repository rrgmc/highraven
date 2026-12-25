package com.rangelreale.highraven.meaning

import java.time.DateTimeException
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** Which sessions an hour lists. */
enum class HoursList(override val wire: String) : Named {
    /** Those whose counted time in it is at least [HoursCount.least]. */
    Worked("worked"),

    /** Those too whose summary changed in it. */
    SummaryOrWorked("summary"),
}

/** What a view of the hours counts as time (docs/protocol.md, "What an hour counts"). */
data class HoursCount(
    /** The time that a session waited for my answer counts too. */
    val waiting: Boolean = false,
    /** The time while only subagents or its own tasks run is working. */
    val background: Boolean = true,
    /** That a wait counts for. Zero for no limit. */
    val longestWait: Duration = Duration.ofMinutes(30),
    /** Of counted time in an hour, to be listed. */
    val least: Duration = Duration.ofMinutes(1),
    val list: HoursList = HoursList.Worked,
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("waiting", JsonPrimitive(waiting))
        put("background", JsonPrimitive(background))
        put("longest_wait_seconds", JsonPrimitive(longestWait.seconds))
        put("least_seconds", JsonPrimitive(least.seconds))
        put("list", JsonPrimitive(list.wire))
    }

    companion object {
        fun fromJson(json: JsonObject): HoursCount {
            val default = HoursCount()
            return HoursCount(
                json.flagOrNull("waiting") ?: default.waiting,
                json.flagOrNull("background") ?: default.background,
                json.durationOrNull("longest_wait_seconds") ?: default.longestWait,
                json.durationOrNull("least_seconds") ?: default.least,
                named<HoursList>(json.text("list")) ?: default.list,
            )
        }

        /** Null when it is no number. One that is no time is none at all, as on the desktop. */
        private fun JsonObject.durationOrNull(key: String): Duration? {
            val value = (this[key] as? JsonPrimitive)?.takeUnless { it.isString }?.content?.toDoubleOrNull() ?: return null
            return if (value.isNaN()) null else Duration.ofSeconds(long(key).coerceAtLeast(0))
        }
    }
}

/** The settings of a view of the hours, in the format of the desktop's panel. */
data class HoursSettings(
    val filter: SessionFilter = SessionFilter(),
    val count: HoursCount = HoursCount(),
    /** What a line says beside the project. Only the machine counts here. */
    val columns: List<GroupLevel> = emptyList(),
    /** As it was read. What only a newer version knows of it is written back. */
    val stored: JsonObject = NoJson,
) {
    val showsMachine: Boolean get() = GroupLevel.Machine in columns

    fun withMachine(shows: Boolean) = copy(columns = columns - GroupLevel.Machine + listOfNotNull(GroupLevel.Machine.takeIf { shows }))

    fun toJson(): JsonObject {
        val before = fromJson(stored)
        val written = mutableMapOf<String, JsonElement>()
        filter.toJson(stored.obj("filter")).let { if (it.isNotEmpty()) written["filter"] = it }
        // What was not changed stays as a newer version wrote it, with the names that are not known here.
        val names = stored["columns"]?.takeIf { columns == before.columns } ?: jsonTexts(columns.map { it.wire })
        if (names != JsonArray(emptyList())) written["columns"] = names
        val counted = stored.obj("count")
        val list = counted["list"]?.takeIf { count.list == before.count.list }
        written["count"] = JsonObject(counted + count.toJson() + listOfNotNull(list?.let { "list" to it }))
        return JsonObject(stored - setOf("filter", "columns") + written)
    }

    companion object {
        fun fromJson(json: JsonObject) = HoursSettings(
            SessionFilter.fromJson(json.obj("filter")),
            HoursCount.fromJson(json.obj("count")),
            json.texts("columns").mapNotNull { named<GroupLevel>(it) }.distinct(),
            json,
        )
    }
}

/** What is asked of `GET /hours`. Two that are equal have the same answer at the same time. */
data class HoursRequest(
    /** Null for today, which goes on to the next day at midnight. */
    val day: LocalDate?,
    val filter: SessionFilter,
    val count: HoursCount,
) {
    val query: Map<String, String>
        get() = buildMap {
            if (day != null) put("day", "$day")
            if (filter != SessionFilter()) put("filter", "${filter.toJson(NoJson)}")
            put("count", "${count.toJson()}")
        }
}

/** An hour's heading, and a line for each session that it lists. */
data class Hour(
    /** Null for a time that makes no sense. */
    val start: Instant?,
    val end: Instant?,
    val isCurrent: Boolean,
    /** At its end, or now, of every session that the filter lets in, listed or not. */
    val needsInput: Int,
    val stuck: Int,
    /** During it. */
    val ended: Int,
    /** Of those it lists. Sessions that work at once add up, so it can pass the hour. */
    val counted: Long,
    val sessions: List<HourSession>,
) {
    companion object {
        /** As the desktop does: those whose summary changed in their order, then the others. */
        internal fun fromJson(json: JsonObject): Hour {
            val sessions = LinkedHashMap<String, HourSession>()
            for (line in json.objects("lines")) {
                sessions[line.text("session")] = HourSession.named(line).copy(
                    summary = line.text("summary"),
                    state = named<SessionState>(line.text("state")) ?: SessionState.Unknown,
                    isStuck = line.flag("stuck"),
                )
            }
            for (one in json.objects("sessions")) {
                val times = WorkTimes.fromJson(one)
                // An older collector counts working time alone, and does not say so.
                val counted = one.longOrNull("counted_seconds") ?: times.worked
                val known = sessions[one.text("session")] ?: HourSession.named(one)
                sessions[known.id] = known.copy(times = times, counted = counted)
            }
            return Hour(
                json.time("start"),
                json.time("end"),
                json.flag("current"),
                json.int("needs_input"),
                json.int("stuck"),
                json.int("ended"),
                json.longOrNull("counted_seconds") ?: json.long("worked_seconds"),
                sessions.values.toList(),
            )
        }
    }
}

/** A session in an hour. */
data class HourSession(
    val id: String,
    val title: String,
    val project: String,
    val machine: String,
    /** The newest of the hour. Empty when it did not change in it. */
    val summary: String = "",
    /** At the end of the hour, or now. Only known when its summary changed. */
    val state: SessionState? = null,
    val isStuck: Boolean = false,
    /** What the settings count of [times]. */
    val counted: Long = 0,
    /** All of them, whatever counts. */
    val times: WorkTimes = WorkTimes(),
) {
    companion object {
        internal fun named(json: JsonObject) =
            HourSession(json.text("session"), json.text("title"), json.text("project"), json.text("machine"))
    }
}

/** The answer of `GET /hours`. Its days and hours are those of the collector's clock and time zone. */
data class HoursDay(
    /** Null when it did not say. */
    val day: LocalDate?,
    val today: LocalDate?,
    /** The oldest one that it still knows something of. */
    val firstDay: LocalDate?,
    /** The newest first, without those in which nothing happened. */
    val hours: List<Hour>,
) {
    val counted: Long get() = hours.sumOf { it.counted }

    companion object {
        fun fromJson(json: JsonObject) =
            HoursDay(json.day("day"), json.day("today"), json.day("first_day"), json.objects("hours").map(Hour::fromJson))

        private fun JsonObject.day(key: String): LocalDate? = try {
            LocalDate.parse(text(key))
        } catch (_: DateTimeException) {
            null
        }
    }
}

/**
 * "14:00–15:00" in [zone], this device's. When that is another one than the collector's, an hour of
 * its [day] can begin on another day here, which it then says: "Nov 30 23:00–00:00".
 */
fun Hour.span(day: LocalDate?, zone: ZoneId, to: String = "–"): String {
    val times = Texts.clock(start, zone) + to + Texts.clock(end, zone)
    val here = start?.atZone(zone)?.toLocalDate()
    return if (day == null || here == null || here == day) times else "${Texts.shortDay(here)} $times"
}
