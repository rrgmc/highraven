package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

/** What only the phones do: tests/cases/README.md, "mobile/layouts.json". */
@RunWith(Parameterized::class)
class LayoutCasesTest(private val case: SharedCase) {
    private val input = case.input

    @Test
    fun isAsOnEveryPhone() = when (input.text("rule")) {
        "choices" -> case.expectChoices()
        "rows" -> case.expectRows()
        "one_line" -> showsOneLine()
        "summary_room" -> leavesOutWhatHasNoRoom()
        else -> isBuiltIn()
    }

    private fun showsOneLine() {
        val look = SessionLook.fromJson(input.obj("choices"))
        val brief = Session.fromJson(input.obj("session")).repoBrief(look, checkNotNull(input.time("now")))
        case.expect(
            if (brief == null) {
                JsonNull
            } else {
                buildJsonObject {
                    put("name", JsonPrimitive(brief.line.name))
                    put("branch", JsonPrimitive(brief.line.branch))
                    put("pull", JsonPrimitive(brief.pull?.number))
                    put("others", JsonPrimitive(brief.others))
                }
            },
        )
    }

    private fun leavesOutWhatHasNoRoom() {
        val parts = input.objects("parts").map { part -> checkNotNull(named<SummaryPart>(part.text("part"))) to part.int("width") }
        val fits = SummaryPart.fitting(parts, input.int("gap"), input.int("room"))
        case.expect(jsonTexts(parts.filterIndexed { at, _ -> fits[at] }.map { it.first.wire }))
    }

    private fun isBuiltIn() {
        val layout = checkNotNull(SessionLayouts()[input.text("id")])
        assertEquals(true, layout.isBuiltIn)
        case.expect(buildJsonObject {
            put("name", JsonPrimitive(layout.name))
            put("choices", unlikeFull(layout.look))
        })
    }

    private fun unlikeFull(look: SessionLook): JsonObject {
        val full = SessionLook().toJson()
        return JsonObject(look.toJson().filter { (key, value) -> full[key] != value })
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of(
            "mobile/layouts.json",
            "rule",
            mapOf(
                "choices" to setOf("choices"),
                "rows" to setOf("rows"),
                "one_line" to setOf("now", "choices", "session"),
                "summary_room" to setOf("room", "gap", "parts"),
                "built_in" to setOf("id"),
            ),
        )
    }
}
