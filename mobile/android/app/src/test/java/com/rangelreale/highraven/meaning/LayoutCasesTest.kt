package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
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
        "branches" -> case.expectBranches()
        "one_line" -> showsOneLine()
        "built_in" -> isBuiltIn()
        else -> convertsTheSwitches()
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

    private fun isBuiltIn() {
        val layout = checkNotNull(SessionLayouts()[input.text("id")])
        assertEquals(true, layout.isBuiltIn)
        case.expect(buildJsonObject {
            put("name", JsonPrimitive(layout.name))
            put("choices", unlikeFull(layout.look))
        })
    }

    private fun convertsTheSwitches() {
        val views = Views.fromJson(input)
        val symbols = SymbolLook(input.obj("symbols").flag("state"), input.obj("symbols").flag("status"))
        var made = 0
        fun convert(views: Views, layouts: SessionLayouts) = convertedLooks(views, symbols, layouts) { "new-${++made}" }
        val (layouts, converted) = convert(views, SessionLayouts.fromJson(input.obj("layouts")))
        case.expect(
            buildJsonObject {
                put("default", JsonPrimitive(layouts.standard.id))
                put(
                    "layouts",
                    JsonArray(
                        layouts.own.map {
                            buildJsonObject {
                                put("id", JsonPrimitive(it.id))
                                put("name", JsonPrimitive(it.name))
                                put("choices", unlikeFull(it.look))
                            }
                        },
                    ),
                )
                put("views", JsonObject(converted.views.associate { it.id to (it.settings["layout"] ?: JsonNull) }))
            },
        )
        // The old switches stay, for an older version.
        for ((before, after) in views.views.zip(converted.views)) {
            val named = before.settings.filterKeys { it == "layout" }
            assertEquals(before, after.copy(settings = JsonObject(after.settings - "layout" + named)))
        }
        // Again, also from what was written, it changes nothing.
        assertEquals(ConvertedLooks(layouts, converted), convert(converted, layouts))
        val read = SessionLayouts.fromJson(layouts.toJson())
        assertEquals(layouts.toJson(), convert(Views.fromJson(converted.toJson()), read).layouts.toJson())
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
                "branches" to setOf("now", "choices", "session"),
                "one_line" to setOf("now", "choices", "session"),
                "built_in" to setOf("id"),
                "conversion" to setOf("symbols", "layouts", "views"),
            ),
        )
    }
}
