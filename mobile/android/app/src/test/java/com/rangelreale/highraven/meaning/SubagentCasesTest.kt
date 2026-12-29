package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.buildJsonObject
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class SubagentCasesTest(private val case: SharedCase) {
    private val session = Session.fromJson(case.input.obj("session"))
    private val now = checkNotNull(case.input.time("now"))

    @Test
    fun listsTheSubagents() {
        val subagents = Subagents.of(session, now)
        case.expect(
            buildJsonObject {
                say(
                    "lines",
                    subagents.lines.map { line ->
                        buildJsonObject {
                            say("name", line.name)
                            say("about", line.about)
                            say("depth", line.depth)
                            say("asks", line.asks)
                            say("over", line.isOver)
                        }
                    },
                )
                say("others", subagents.others)
            },
        )
    }

    /** The last copy is read again at each start. */
    @Test
    fun isTheSameWhenItWasWritten() = assertEquals(session, Session.fromJson(session.toJson()))

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("subagents.json", setOf("session", "now"))
    }
}
