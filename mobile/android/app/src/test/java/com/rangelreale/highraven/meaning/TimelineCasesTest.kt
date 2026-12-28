package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import java.time.Instant
import java.time.ZoneOffset
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class TimelineCasesTest(private val case: SharedCase) {
    @Test
    fun readsTurns() {
        val now = checkNotNull(case.input.time("now"))
        val page = ActivityPage.fromJson(case.input)
        val timeline = Timeline(page.entries, more = if (case.input.flagOrNull("is_complete") == false) "1" else "")
        val open = case.input.texts("open").map { "t:$it" }.toSet()
        case.expect(JsonArray(timeline.rows(ZoneOffset.of(case.input.text("utc_offset")), open, case.input.time("look")).map { told(it, now) }))
    }

    private fun told(row: Timeline.Row, now: Instant): JsonObject = buildJsonObject {
        when (row) {
            is Timeline.Row.Day -> {
                put("day", JsonPrimitive(row.day.toString()))
                if (row.isPartial) say("partial", true) else put("text", JsonPrimitive(Texts.turnsOfDay(row.turns, row.waits)))
                put(
                    "spells",
                    JsonArray(
                        row.spells.map {
                            buildJsonObject {
                                say("spent", it.spent.wire)
                                say("from", it.from)
                                say("to", it.to)
                            }
                        },
                    ),
                )
            }
            is Timeline.Row.Turn -> {
                say("turn", row.turn.entries.first().cursor)
                say("text", Texts.turn(row.turn, now))
                say("waited", Texts.waited(row.turn))
                say("open", row.isOpen)
                put(
                    "lines",
                    JsonArray(
                        row.lines.map {
                            buildJsonObject {
                                say("kind", it.kind.wire)
                                say("text", it.text)
                                say("link", it.link)
                            }
                        },
                    ),
                )
            }
            is Timeline.Row.Entry -> {
                say("entry", row.entry.cursor)
                row.lasted?.let { put("seconds", JsonPrimitive(it)) }
            }
            is Timeline.Row.Idle -> say("idle", Texts.idleFor(row.seconds))
            Timeline.Row.Look -> say("look", Texts.LOOKED_HERE)
            is Timeline.Row.Moment -> {
                say("moment", row.entry.cursor)
                say("text", Texts.activity(row.entry, ZoneOffset.UTC))
            }
        }
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("timeline.json", setOf("entries", "now", "utc_offset"), optional = setOf("is_complete", "open", "look"))
    }
}
