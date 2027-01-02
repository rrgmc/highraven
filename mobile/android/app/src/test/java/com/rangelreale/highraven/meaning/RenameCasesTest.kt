package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import com.rangelreale.highraven.live.SessionChange
import kotlinx.serialization.json.JsonNull
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class RenameCasesTest(private val case: SharedCase) {
    @Test
    fun saysWhatIsAskedOfTheCollector() {
        val session = Session.fromJson(case.input.obj("session"))
        val asked = session.newTitle(before = case.input.text("before"), typed = case.input.text("typed"))
        case.expect(asked?.let { SessionChange.SetTitle(it.text).body } ?: JsonNull)
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("mobile/rename.json", setOf("session", "before", "typed"))
    }
}
