package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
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
    fun tellsWhatHappened() {
        val zone = ZoneOffset.of(case.input.text("utc_offset"))
        val page = ActivityPage.fromJson(case.input)
        val timeline = Timeline(page.entries, more = if (case.input.flagOrNull("is_complete") == false) "1" else "")
        case.expect(JsonArray(timeline.rows(zone, case.input.time("look")).map { told(it, zone) }))
    }

    private fun told(row: Timeline.Row, zone: ZoneOffset): JsonObject = buildJsonObject {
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
            is Timeline.Row.Entry -> {
                say("entry", row.entry.cursor)
                say("text", timelineText(row.entry, zone))
                row.waited?.let { say("waited", Texts.waited(it)) }
            }
            Timeline.Row.Look -> say("look", Texts.LOOKED_HERE)
        }
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("timeline.json", setOf("entries", "utc_offset"), optional = setOf("is_complete", "look"))
    }
}
