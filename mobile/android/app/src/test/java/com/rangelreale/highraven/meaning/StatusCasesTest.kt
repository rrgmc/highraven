package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class StatusCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun saysWhatItDoes() {
        val session = Session.fromJson(case.input.obj("session"))
        case.expect(
            buildJsonObject {
                put("status", session.status.toJson())
                session.work?.let { put("work", it.toJson()) }
                put("depends_on_me", JsonPrimitive(session.dependsOnMe))
                if (session.isFinishedAndMerged) put("finished_and_merged", JsonPrimitive(true))
            },
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = listOf("status.json", "attention/status.json").flatMap { SharedCases.of(it, setOf("session")) }
    }
}
