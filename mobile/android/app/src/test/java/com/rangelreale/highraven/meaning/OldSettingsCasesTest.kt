package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class OldSettingsCasesTest(private val case: SharedCase) {
    private val view = View.fromJson(
        JsonObject(
            mapOf("id" to JsonPrimitive("a"), "type" to JsonPrimitive(View.SESSIONS), "settings" to case.input.obj("settings")),
        ),
    )

    @Test
    fun aViewIsReadWithOneStatus() = case.expect(view.settings)

    /** What is written is no longer the old form. */
    @Test
    fun aViewIsWrittenWithOneStatus() = case.expect(view.toJson().obj("settings"))

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("old_settings.json", setOf("settings"))
    }
}
