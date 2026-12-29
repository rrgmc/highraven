package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import java.time.ZoneOffset
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class UsageCasesTest(private val case: SharedCase) {
    private val readings = usageFrom(case.input)
    private val sessions = case.input.objects("sessions").map(Session::fromJson)
    private val settings = UsageSettings.fromJson(case.input.obj("settings"))
    private val now = checkNotNull(case.input.time("now"))
    private val zone = ZoneOffset.of(case.input.text("utc_offset"))

    @Test
    fun showsTheAccounts() = case.expect(
        JsonArray(
            usageOf(readings, sessions, settings, now).map { account ->
                buildJsonObject {
                    put("title", JsonPrimitive(account.title))
                    put("agent", JsonPrimitive(Texts.agent(account.agent)))
                    put("sessions", JsonPrimitive(account.sessions))
                    say("read", Texts.readAgo(account.takenAt, now))
                    say("old", account.isOld)
                    say("limits", account.limits.map(::told))
                    account.trouble?.let { say("trouble", Texts.usageTrouble(it, account.agent)) }
                }
            },
        ),
    )

    private fun told(limit: UsageLimit) = buildJsonObject {
        say("name", Texts.usageLimit(limit))
        say("text", Texts.usage(limit, now, zone))
        limit.usedAt(now)?.let { put("used", JsonPrimitive(it)) }
    }

    /** Both are read again at each start. */
    @Test
    fun isTheSameWhenItWasWritten() {
        assertEquals(readings, readings.map { UsageReading.fromJson(it.toJson()) })
        val written = UsageSettings.fromJson(settings.toJson())
        assertEquals(settings.copy(stored = written.stored), written)
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("usage.json", setOf("usage", "sessions", "settings", "now", "utc_offset"))
    }
}
