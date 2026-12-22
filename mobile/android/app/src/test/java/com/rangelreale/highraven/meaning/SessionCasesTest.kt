package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class SessionCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    private val session = Session.fromJson(case.input.obj("session"))

    /** What is expected names only the fields that the case is about. */
    @Test
    fun reads() {
        val read = session.toJson()
        assertTrue(case.expectedKeys.isNotEmpty())
        case.expect(JsonObject(case.expectedKeys.associateWith { read[it] ?: JsonNull }))
    }

    @Test
    fun isTheSameAfterItsCopyWasReadAgain() {
        assertEquals(session, Session.fromJson(checkNotNull(jsonObjectOf(session.toJson().toString()))))
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("session.json", setOf("session"))
    }
}
