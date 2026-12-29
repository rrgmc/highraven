package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

@RunWith(Parameterized::class)
class CountsCasesTest(private val case: SharedCase) {
    private val sessions = case.input.objects("sessions").map(Session::fromJson)
    private val settings = SessionCountsSettings.fromJson(case.input.obj("settings"))
    private val now = checkNotNull(case.input.time("now"))

    private fun shown(sessions: List<Session>, settings: SessionCountsSettings) = sessionCountsOf(sessions, Categories(), settings, now)

    @Test
    fun countsTheGroups() {
        val counts = shown(sessions, settings)
        case.expect(
            buildJsonObject {
                put("view", JsonPrimitive(settings.view.wire))
                put("centered", JsonPrimitive(settings.centered))
                put("count", JsonPrimitive(counts.count))
                put("needs_input", JsonPrimitive(counts.needsInput))
                put("groups", groupsAt(counts.groups, 0))
                put("columns", jsonTexts(counts.columns.map { it.value }))
            },
        )
    }

    /** The collector sends them in any order, and settings are read again at each start. */
    @Test
    fun isTheSameFromAnotherOrderAndFromWrittenSettings() =
        assertEquals(shown(sessions, settings), shown(sessions.reversed(), SessionCountsSettings.fromJson(settings.toJson())))

    /** So a tap on a box lists as many sessions as the box says. */
    @Test
    fun eachGroupHoldsAsManyAsItSays() {
        val counts = shown(sessions, settings)
        val listed = sessionListOf(sessions, Categories(), settings.asList.copy(group = emptyList()), now)
            .rows.filterIsInstance<SessionList.SessionRow>().map { it.session }
        for (group in counts.groups) assertEquals(group.path, group.count, listed.count { GroupPlace(settings.group, group.path).holds(it) })
        assertEquals(counts.count, listed.count { GroupPlace(settings.group, "").holds(it) })
    }

    /** Every box, once, in each view. */
    @Test
    fun theBoxesHaveAllSessions() {
        val counts = shown(sessions, settings)
        val boxes = counts.parts(settings.group).filterIsInstance<SessionCounts.Block>().flatMap { it.groups }.flatMap { it.boxes }
        assertEquals(counts.count, boxes.sumOf { it.count })
    }

    private fun groupsAt(rows: List<SessionList.GroupRow>, depth: Int): JsonArray = JsonArray(
        rows.withIndex().filter { it.value.depth == depth }.map { (index, row) ->
            buildJsonObject {
                put("group", JsonPrimitive(row.level.wire))
                put("value", JsonPrimitive(row.value))
                put("label", JsonPrimitive(row.label))
                put("path", JsonPrimitive(row.path))
                put("count", JsonPrimitive(row.count))
                say("needs_input", row.needsInput)
                say("stuck", row.stuck)
                say("list", groupsAt(rows.drop(index + 1).takeWhile { it.depth > depth }, depth + 1))
            }
        },
    )

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("counts.json", setOf("now", "sessions", "settings"))
    }
}
