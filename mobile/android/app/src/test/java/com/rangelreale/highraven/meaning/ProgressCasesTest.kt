package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class ProgressCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun showsTheProgress() {
        val shown = Session.fromJson(case.input.obj("session")).shownProgress(checkNotNull(case.input.time("now")))
        case.expect(
            if (shown == null) JsonNull else buildJsonObject {
                put("source", JsonPrimitive(shown.source.name.lowercase()))
                put("percent", JsonPrimitive(shown.percent))
                put("guess", JsonPrimitive(shown.isGuess))
                put("done", JsonPrimitive(shown.done))
                put("total", JsonPrimitive(shown.total))
                put("step", JsonPrimitive(shown.step))
                put("step_from", JsonPrimitive(if (shown.isStepReported) "report" else "tasks"))
                put("steps", if (shown.steps.isEmpty()) JsonNull else JsonArray(shown.steps.map { JsonPrimitive(it.wire) }))
                if (shown.shares.isNotEmpty()) put("shares", JsonArray(shown.shares.map { JsonPrimitive(it) }))
                put("old", JsonPrimitive(shown.isOld))
                put("left_s", JsonPrimitive(shown.secondsLeft))
                shown.secondsLeftFrom?.let { put("left_from_s", JsonPrimitive(it)) }
                put("at_least", JsonPrimitive(shown.isLeftAtLeast))
                put("left_after", JsonPrimitive(shown.leftAfter))
            },
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("progress.json", setOf("session", "now"))
    }
}
