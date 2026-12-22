package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class HoursSettingsCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    private val settings = HoursSettings.fromJson(case.input.obj("settings"))

    @Test
    fun asksForTheHours() = case.expect(
        buildJsonObject {
            put("filter", settings.filter.toJson(NoJson))
            put("count", settings.count.toJson())
            put("columns", jsonTexts(settings.columns.map { it.wire }))
        },
    )

    /** What is asked is what is said above, and written settings ask the same. */
    @Test
    fun theRequestAndWrittenSettingsAreTheSame() {
        val query = HoursRequest(null, settings.filter, settings.count).query
        assertEquals(settings.count.toJson(), jsonObjectOf(query.getValue("count")))
        assertEquals(settings.filter.toJson(NoJson), query["filter"]?.let { jsonObjectOf(it) } ?: JsonObject(emptyMap()))
        val again = HoursSettings.fromJson(settings.toJson())
        assertEquals(settings.copy(stored = again.stored), again)
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("hours_settings.json", setOf("settings"))
    }
}
