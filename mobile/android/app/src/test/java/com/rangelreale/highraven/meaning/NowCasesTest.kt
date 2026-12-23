package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.buildJsonObject
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class NowCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    private val given = case.input.objects("sessions").map(Session::fromJson)

    @Test
    fun ordersTheCards() {
        val now = nowListOf(given)
        fun ids(sessions: List<Session>) = jsonTexts(sessions.map { it.id })
        case.expect(
            buildJsonObject {
                put("depend_on_me", ids(now.dependOnMe))
                put("working", ids(now.working))
                put("to_finish", ids(now.toFinish))
                put("idle", ids(now.idle))
            },
        )
    }

    /** The collector sends them in any order. */
    @Test
    fun isTheSameFromAnotherOrder() = assertEquals(nowListOf(given), nowListOf(given.reversed()))

    /** The number of the cards is the one that the desktop's tray says. */
    @Test
    fun hasACardForWhatDependsOnMe() {
        assertEquals(given.filter { !it.isArchived && it.dependsOnMe }.toSet(), nowListOf(given).dependOnMe.toSet())
    }


    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("mobile/now.json", setOf("sessions"))
    }
}
