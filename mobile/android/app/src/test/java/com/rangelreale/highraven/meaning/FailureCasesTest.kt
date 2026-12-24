package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import java.time.ZoneOffset
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class FailureCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun saysWhyItFailed() {
        val session = Session.fromJson(case.input.obj("session"))
        val now = checkNotNull(case.input.time("now"))
        case.expect(JsonPrimitive(Texts.failure(session, now, ZoneOffset.of(case.input.text("utc_offset")))))
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("mobile/failure.json", setOf("session", "now", "utc_offset"))
    }
}
