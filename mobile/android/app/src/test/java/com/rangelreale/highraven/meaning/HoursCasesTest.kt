package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class HoursCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun listsTheHours() {
        val day = HoursDay.fromJson(case.input.obj("answer"))
        case.expect(
            buildJsonObject {
                put("counted_seconds", JsonPrimitive(day.counted))
                put("hours", JsonArray(day.hours.map(::jsonOf)))
            },
        )
    }

    private fun jsonOf(hour: Hour) = buildJsonObject {
        say("start", hour.start)
        say("end", hour.end)
        say("current", hour.isCurrent)
        say("needs_input", hour.needsInput)
        say("stuck", hour.stuck)
        say("ended", hour.ended)
        put("counted_seconds", JsonPrimitive(hour.counted))
        put("sessions", JsonArray(hour.sessions.map(::jsonOf)))
    }

    private fun jsonOf(one: HourSession) = buildJsonObject {
        put("session", JsonPrimitive(one.id))
        say("title", one.title)
        say("project", one.project)
        say("machine", one.machine)
        say("summary", one.summary)
        one.state?.let { put("state", JsonPrimitive(it.wire)) }
        say("stuck", one.isStuck)
        put("counted_seconds", JsonPrimitive(one.counted))
        say("worked_seconds", one.times.worked)
        say("waiting_seconds", one.times.waiting)
        say("idle_seconds", one.times.idle)
        say("background_seconds", one.times.background)
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("hours.json", setOf("answer"))
    }
}
