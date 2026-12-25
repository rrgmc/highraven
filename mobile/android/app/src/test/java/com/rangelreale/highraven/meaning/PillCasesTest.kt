package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class PillCasesTest(private val case: SharedCase) {
    @Test
    fun choosesPills() {
        val settings = SessionListSettings.fromJson(case.input.obj("settings"))
        val look = SessionLook.fromJson(case.input.obj("choices"))
        val list = sessionListOf(
            case.input.objects("sessions").map(Session::fromJson),
            Categories.fromJson(NoJson),
            settings,
            checkNotNull(case.input.time("now")),
            accounts = accountsFrom(case.input),
        )
        case.expect(
            JsonObject(
                list.rows.filterIsInstance<SessionList.SessionRow>().associate { (session) ->
                    val pills = pillsOf(session, look, settings.group, list.differing)
                    session.id to jsonTexts(pills.map { (if (it.isIcon) "icon:" else "") + it.level.wire })
                },
            ),
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("pills.json", setOf("now", "settings", "choices", "sessions"), setOf("accounts"))
    }
}
