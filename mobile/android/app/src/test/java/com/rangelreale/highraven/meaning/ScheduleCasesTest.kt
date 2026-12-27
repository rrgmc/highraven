package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import java.time.Instant
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class ScheduleCasesTest(private val case: SharedCase) {
    @Test
    fun saysWhenTheNextOneComes() {
        val now = checkNotNull(case.input.time("now"))
        val session = Session.fromJson(case.input.obj("session"))
        fun time(at: Instant?) = JsonPrimitive(at?.let(::timeToText))
        fun json(its: ReportSchedule?): JsonElement = if (its == null) JsonNull else buildJsonObject {
            put("due", time(its.due))
            put("ends", time(its.ends))
        }
        case.expect(
            buildJsonObject {
                put("progress", json(session.progressSchedule(now)))
                put("summary", json(session.summarySchedule(now)))
            },
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("schedules.json", setOf("session", "now"))
    }
}
