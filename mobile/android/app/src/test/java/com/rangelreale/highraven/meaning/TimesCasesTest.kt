package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class TimesCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun countsOn() {
        fun time(key: String) = checkNotNull(case.input.time(key))
        val times = Session.fromJson(case.input.obj("session")).timesAt(time("received_at"), time("now"))
        case.expect(
            buildJsonObject {
                put("worked", JsonPrimitive(times.worked))
                put("waiting", JsonPrimitive(times.waiting))
                put("idle", JsonPrimitive(times.idle))
                put("background", JsonPrimitive(times.background))
            },
        )
    }


    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("times.json", setOf("session", "received_at", "now"))
    }
}
