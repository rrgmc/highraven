package com.rangelreale.highraven.meaning

import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

class SessionCountsTest {
    private fun json(text: String) = checkNotNull(jsonObjectOf(text))

    @Test
    fun writesOnlyWhatIsNotTheDefault() {
        assertEquals(json("""{"group": ["project", "status"]}"""), SessionCountsSettings().toJson())
        assertEquals(
            json("""{"group": [], "view": "cards", "centered": true, "archived": true, "archived_only": true}"""),
            SessionCountsSettings(group = emptyList(), view = CountsView.Cards, centered = true, archived = true, onlyArchived = true).toJson(),
        )
    }

    @Test
    fun keepsWhatANewerVersionKnows() {
        val newer = json("""{"group": ["mood", "status"], "view": "pie", "filter_from": "x", "slices": 3}""")
        assertEquals(newer, SessionCountsSettings.fromJson(newer).toJson())
        val changed = SessionCountsSettings.fromJson(newer).copy(view = CountsView.Table, group = listOf(GroupLevel.Agent)).toJson()
        assertEquals(json("""{"group": ["agent"], "view": "table", "filter_from": "x", "slices": 3}"""), changed)
        val again = SessionCountsSettings.fromJson(changed).copy(view = CountsView.Boxes).toJson()
        assertFalse("view" in again)
    }

    @Test
    fun aGroupIsNoneOfOtherLevels() {
        val session = Session.fromJson(json("""{"id": "a", "state": "working", "project": "a/b", "machine": "laptop"}"""))
        val levels = listOf(GroupLevel.Project, GroupLevel.Status)
        assertEquals(true, GroupPlace(levels, "project=a%2Fb").holds(session))
        assertEquals(listOf(GroupLevel.Status), GroupPlace(levels, "project=a%2Fb").inner)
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

    /** Else they have whole names again, on more lines. */
    @Test
    fun boxesStayInOneLineWhileTheirNamesCanBeRead() {
        assertEquals(listOf(4), boxesInLines(4, 140, 300, 10, cut = 67))
        assertEquals(listOf(2, 2), boxesInLines(4, 140, 300, 10, cut = 68))
        assertEquals(emptyList<Int>(), boxesInLines(0, 140, 300, 10, cut = 67))
    }

    @Test
    fun aGroupHasItsShortNameAndTalkBackTheFullOne() {
        val sessions = listOf(Session.fromJson(json("""{"id": "a", "state": "working", "project": "example/shop"}""")))
        fun counts(looks: PillLooks) = sessionCountsOf(sessions, Categories(), SessionCountsSettings(), Instant.EPOCH, looks = looks)
        val plain = counts(PillLooks())
        assertEquals(listOf("shop", "shop · Working"), plain.groups.map(plain::nameOf))
        assertEquals(listOf("example/shop", "example/shop · Working"), plain.groups.map(plain::fullNameOf))
        val mine = counts(PillLooks().with(ChosenLook("project", "example/shop", PillLook(shows = PillLook.Shows.Text, text = "Web shop"))))
        assertEquals("Web shop · Working", mine.nameOf(mine.groups.last()))
        assertEquals("example/shop · Working", mine.fullNameOf(mine.groups.last()))
    }
}
