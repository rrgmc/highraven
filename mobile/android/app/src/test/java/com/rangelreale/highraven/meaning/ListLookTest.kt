package com.rangelreale.highraven.meaning

import org.junit.Assert.assertEquals
import org.junit.Test
import java.time.Instant
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds

/** What is behind the rows of a list. */
class ListLookTest {
    private val latest = RowsLook(highlight = RowsLook.Highlighted.Stays, stripes = false)
    private val striped = RowsLook(stripes = true)

    /** Each session has the hour in which it was active last, and "|" begins another group. */
    private fun grounds(hours: String, look: RowsLook, order: SessionOrder = SessionOrder.Title): String {
        val ids = ('a'..'h').iterator()
        val sessions = hours.split("|").flatMapIndexed { project, group ->
            group.map { hour ->
                val id = ids.next()
                val at = if (hour == '-') "" else """, "last_event_at": "2026-12-01T0$hour:00:00Z""""
                Session.fromJson(checkNotNull(jsonObjectOf("""{"id": "$id", "title": "$id", "project": "p$project"$at}""")))
            }
        }
        val settings = SessionListSettings(group = if ("|" in hours) listOf(GroupLevel.Project) else emptyList(), order = order)
        val list = sessionListOf(sessions, Categories(), settings, Instant.parse("2026-12-01T12:00:00Z"))
        // "a=" is striped, and "a*" the last active one.
        return list.rows.grounds(look, order).toSortedMap().map { (id, ground) -> id + if (ground.isLatest) "*" else "=" }.joinToString("")
    }

    @Test
    fun theLastActiveOneAndEachSecondRowStandOut() {
        val both = striped.copy(highlight = RowsLook.Highlighted.Fades)
        val byActivity = SessionOrder.LastActivity
        assertEquals("plain rows", "", grounds("123|45", RowsLook(stripes = false)))
        assertEquals("every second one is striped", "b=d=", grounds("1234", striped))
        assertEquals("the stripes start again in each group", "b=e=", grounds("123|45|6", striped))
        assertEquals("the last active one", "b*", grounds("132", latest))
        assertEquals("the last active one of each group", "b*e*", grounds("132|45", latest))
        assertEquals("one without a time", "b*", grounds("-1", latest))
        assertEquals("the first of two as late", "b*", grounds("1221", latest))
        assertEquals("one alone in its group", "", grounds("1|2", latest))
        assertEquals("in a list by last activity it is the first", "", grounds("321", latest, byActivity))
        assertEquals("the last active one goes before a stripe", "b=d*", grounds("1324", both))
        assertEquals("only stripes by last activity", "a=b=", grounds("1324", both, byActivity))
    }

    /** Before the stripes and the last active one. A guess has only those. */
    @Test
    fun whatNeedsMeHasAGroundOfItsOwn() {
        fun one(id: String, more: String = "") = Session.fromJson(
            checkNotNull(jsonObjectOf("""{"id": "$id", "title": "$id", "last_event_at": "2026-12-01T09:00:00Z", "state": "needs_input"$more}""")),
        )
        val sessions = listOf(one("a"), one("b"), one("c"), one("d", """, "state_confidence": "inferred""""))
        val settings = SessionListSettings(group = listOf(GroupLevel.Project), order = SessionOrder.Title, needsInputFirst = false)
        val list = sessionListOf(sessions, Categories(), settings, Instant.parse("2026-12-01T12:00:00Z"))
        val mine = RowGround(needsMe = true)
        val all = RowsLook(highlight = RowsLook.Highlighted.Stays, stripes = true)
        assertEquals(mapOf("a" to mine, "b" to mine, "c" to mine, "d" to RowGround(isStriped = true)), list.rows.grounds(all, settings.order))
        assertEquals(setOf("a", "b", "c"), list.rows.grounds(RowsLook(stripes = false), settings.order).keys)
        assertEquals(emptyMap<String, RowGround>(), list.rows.grounds(RowsLook(stripes = false, edges = false), settings.order))
        val group = list.rows.first() as SessionList.GroupRow
        assertEquals(4 to 3, group.needsInput to group.surelyNeedsMe)
    }

    @Test
    fun theHighlightStaysAndThenFades() {
        val strengths = listOf(-5, 0, 15, 16, 17, 300).map { Highlight.strengthAt(it.seconds) }
        assertEquals(listOf(1f, 1f, 1f, 0.5f, 0f, 0f), strengths)
        assertEquals(0f, Highlight.strengthAt(Duration.INFINITE))
    }
}
