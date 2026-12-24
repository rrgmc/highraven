package com.rangelreale.highraven.meaning

import org.junit.Assert.assertEquals
import org.junit.Test
import java.time.Instant
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds

/** What is behind the rows of a list. */
class ListLookTest {
    private val latest = SessionLook(highlightsLatest = true)
    private val striped = SessionLook(stripes = true)

    /** Each session has the hour in which it was active last, and "|" begins another group. */
    private fun grounds(hours: String, look: SessionLook, order: SessionOrder = SessionOrder.Title): String {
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
    fun aPlainLookHasNone() = assertEquals("", grounds("123|45", SessionLook()))

    @Test
    fun theStripesStartAgainInEachGroup() {
        assertEquals("b=d=", grounds("1234", striped))
        assertEquals("b=e=", grounds("123|45|6", striped))
    }

    @Test
    fun eachGroupHasItsLastActiveOne() {
        assertEquals("b*", grounds("132", latest))
        assertEquals("b*e*", grounds("132|45", latest))
        assertEquals("b*", grounds("-1", latest))
    }

    @Test
    fun theFirstOfTwoAsLateIsTheOne() = assertEquals("b*", grounds("1221", latest))

    @Test
    fun oneAloneOrInAListByLastActivityIsNotMarked() {
        assertEquals("", grounds("1|2", latest))
        assertEquals("", grounds("321", latest, SessionOrder.LastActivity))
    }

    @Test
    fun theLastActiveOneGoesBeforeAStripe() {
        val both = striped.copy(highlightsLatest = true)
        assertEquals("b=d*", grounds("1324", both))
        assertEquals("a=b=", grounds("1324", both, SessionOrder.LastActivity))
    }

    @Test
    fun theHighlightStaysAndThenFades() {
        val strengths = listOf(-5, 0, 15, 16, 17, 300).map { Highlight.strengthAt(it.seconds) }
        assertEquals(listOf(1f, 1f, 1f, 0.5f, 0f, 0f), strengths)
        assertEquals(0f, Highlight.strengthAt(Duration.INFINITE))
    }
}
