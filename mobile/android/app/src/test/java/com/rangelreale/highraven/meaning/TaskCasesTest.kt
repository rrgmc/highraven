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
class TaskCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    @Test
    fun followsTheTasks() {
        val session = Session.fromJson(case.input.obj("session"))
        val now = checkNotNull(case.input.time("now"))
        case.expect(
            buildJsonObject {
                put("completed", JsonPrimitive(session.tasks.completed))
                put("current", JsonPrimitive(session.tasks.current?.text))
                put("may_be_out_of_date", JsonPrimitive(session.tasksMayBeOutOfDate))
                val left = session.listLeft(now)
                put("left", if (left == null) JsonNull else JsonArray(listOf(JsonPrimitive(left.least), JsonPrimitive(left.most))))
            },
        )
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("tasks.json", setOf("session", "now"))
    }
}
