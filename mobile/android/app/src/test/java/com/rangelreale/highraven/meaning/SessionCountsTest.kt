package com.rangelreale.highraven.meaning

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

class SessionCountsTest {
    private fun json(text: String) = checkNotNull(jsonObjectOf(text))

    @Test
    fun writesOnlyWhatIsNotTheDefault() {
        assertEquals(json("""{"group": ["project", "state"]}"""), SessionCountsSettings().toJson())
        assertEquals(
            json("""{"group": [], "view": "cards", "centered": true, "archived": true, "archived_only": true}"""),
            SessionCountsSettings(group = emptyList(), view = CountsView.Cards, centered = true, archived = true, onlyArchived = true).toJson(),
        )
    }

    @Test
    fun keepsWhatANewerVersionKnows() {
        val newer = json("""{"group": ["mood", "state"], "view": "pie", "filter_from": "x", "slices": 3}""")
        assertEquals(newer, SessionCountsSettings.fromJson(newer).toJson())
        val changed = SessionCountsSettings.fromJson(newer).copy(view = CountsView.Table, group = listOf(GroupLevel.Agent)).toJson()
        assertEquals(json("""{"group": ["agent"], "view": "table", "filter_from": "x", "slices": 3}"""), changed)
        val again = SessionCountsSettings.fromJson(changed).copy(view = CountsView.Boxes).toJson()
        assertFalse("view" in again)
    }

    @Test
    fun aGroupIsNoneOfOtherLevels() {
        val session = Session.fromJson(json("""{"id": "a", "state": "working", "project": "a/b", "machine": "laptop"}"""))
        val levels = listOf(GroupLevel.Project, GroupLevel.State)
        assertEquals(true, GroupPlace(levels, "project=a%2Fb").holds(session))
        assertEquals(listOf(GroupLevel.State), GroupPlace(levels, "project=a%2Fb").inner)
        assertEquals(false, GroupPlace(listOf(GroupLevel.Machine), "project=a%2Fb").holds(session))
    }

    @Test
    fun boxesShareTheWidth() {
        assertEquals(emptyList<Int>(), boxesInLines(0, 100, 300, 10))
        assertEquals(listOf(3), boxesInLines(3, 90, 300, 10))
        assertEquals(listOf(2, 2), boxesInLines(4, 90, 300, 10))
        assertEquals(listOf(3, 2), boxesInLines(5, 90, 300, 10))
        assertEquals("one that is wider than the screen", listOf(1, 1), boxesInLines(2, 400, 300, 10))
    }
}
