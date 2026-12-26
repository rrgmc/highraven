package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import java.time.ZoneOffset
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

/** Only what the line is made from: the line itself does not show it yet (docs/milestones.md, M26). */
@RunWith(Parameterized::class)
class UnseenCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun saysWhatIsNew() {
        val session = Session.fromJson(case.input.obj("session"))
        val now = checkNotNull(case.input.time("now"))
        val words = Texts.unseen(session.unseenSince, now, ZoneOffset.of(case.input.text("utc_offset")))
        case.expect(
            JsonObject(
                mapOf(
                    "bold" to JsonPrimitive(session.isUnseen),
                    "tooltip" to if (session.isUnseen) JsonPrimitive(words) else JsonNull,
                    "said" to if (session.isUnseen) JsonPrimitive(Texts.UNSEEN) else JsonNull,
                ),
            ),
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("unseen.json", setOf("session", "now", "utc_offset"))
    }
}
