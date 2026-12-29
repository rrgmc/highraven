package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class ViewCasesTest(private val case: SharedCase) {
    @get:Rule
    val elsewhere = ElsewhereRule()

    private val given = case.input.objects("sessions").map(Session::fromJson)

    private fun shown(sessions: List<Session>, settings: SessionListSettings) = sessionListOf(
        sessions,
        Categories.fromJson(case.input),
        settings,
        checkNotNull(case.input.time("now")),
        attention = AttentionChoices.fromJson(case.input.obj("attention")),
        looks = PillLooks.fromJson(case.input),
    )

    @Test
    fun filtersGroupsAndOrders() {
        assertEquals("each session needs an ID of its own", given.size, given.map { it.id }.filter { it != "" }.toSet().size)
        val list = shown(given, SessionListSettings.fromJson(case.input.obj("settings")))
        case.expect(
            buildJsonObject {
                put("count", JsonPrimitive(list.count))
                put("needs_input", JsonPrimitive(list.needsInput))
                put("list", listAt(list.rows, 0))
            },
        )
        assertEquals("each row needs a key of its own", list.rows.size, list.rows.map { it.key }.toSet().size)
    }

    /** The collector sends them in any order, and settings are read again at each start. */
    @Test
    fun isTheSameFromAnotherOrderAndFromWrittenSettings() {
        val settings = SessionListSettings.fromJson(case.input.obj("settings"))
        val again = SessionListSettings.fromJson(settings.toJson())
        assertEquals(shown(given, settings), shown(given.reversed(), again))
    }

    /** The rows that are in [depth] groups, each group with what is in it. */
    private fun listAt(rows: List<SessionList.Row>, depth: Int): JsonArray = JsonArray(
        rows.withIndex().filter { it.value.depth == depth }.map { (index, row) ->
            when (row) {
                is SessionList.SessionRow -> JsonPrimitive(row.session.id)
                is SessionList.GroupRow -> buildJsonObject {
                    put("group", JsonPrimitive(row.level.wire))
                    put("value", JsonPrimitive(row.value))
                    put("label", JsonPrimitive(row.label))
                    put("path", JsonPrimitive(row.path))
                    put("count", JsonPrimitive(row.count))
                    say("needs_input", row.needsInput)
                    say("stuck", row.stuck)
                    say("pinned", row.isPinned)
                    say("collapsed", row.isCollapsed)
                    val inIt = rows.drop(index + 1).takeWhile { it.depth > depth }
                    if (row.isCollapsed) assertEquals(emptyList<Any>(), inIt) else put("list", listAt(inIt, depth + 1))
                }
            }
        },
    )

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = listOf("view.json", "attention/view.json").flatMap {
            SharedCases.of(it, setOf("now", "sessions", "settings"), setOf("categories", "attention", "looks"))
        }
    }
}
