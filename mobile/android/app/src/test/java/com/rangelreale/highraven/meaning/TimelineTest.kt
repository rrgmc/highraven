package com.rangelreale.highraven.meaning

import java.time.Instant
import java.time.LocalDate
import java.time.ZoneOffset
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class TimelineTest {
    private val start = Instant.parse("2026-12-01T12:00:00Z")

    /** The higher its number, the newer it is: a minute each. */
    private fun entry(number: Int, kind: ActivityKind = ActivityKind.State) =
        Activity(cursor = "$number", time = start.plusSeconds(60L * number), kind = kind, state = SessionState.Working)

    private fun page(numbers: Iterable<Int>, more: String = "", isStartCut: Boolean = false) =
        SessionHistory(ActivityPage(numbers.map { entry(it) }, more), isStartCut)

    private val Timeline.cursors get() = entries.map { it.cursor.toInt() }

    @Test
    fun olderPagesFollowTheNewestOne() {
        val first = Timeline().withNewest(page(9 downTo 7, more = "7"))
        val both = first.withOlder(page(6 downTo 4))
        assertEquals((9 downTo 4).toList(), both.cursors)
        assertEquals("", both.more)
    }

    @Test
    fun whatWasLoadedStaysWhenTheNewestPageIsAskedForAgain() {
        val loaded = Timeline().withNewest(page(9 downTo 7, more = "7")).withOlder(page(6 downTo 4, more = "4"))
        val again = loaded.withNewest(page(11 downTo 8, more = "8"))
        assertEquals((11 downTo 4).toList(), again.cursors)
        assertEquals("4", again.more)
    }

    /** A late event writes the entries of its session anew. */
    @Test
    fun whatTheNewestPageNoLongerHasIsGone() {
        val loaded = Timeline().withNewest(page(9 downTo 7, more = "7")).withOlder(page(6 downTo 4))
        assertEquals(listOf(10, 9, 7, 6, 5, 4), loaded.withNewest(page(listOf(10, 9, 7, 6), more = "6")).cursors)
        assertEquals(listOf(9, 7), Timeline().withNewest(page(9 downTo 7)).withNewest(page(listOf(9, 7))).cursors)
    }

    /** With a hole between them, what is below it would have no way to be filled. */
    @Test
    fun olderPagesGoWhenTheyNoLongerMeetTheNewestOne() {
        val loaded = Timeline().withNewest(page(9 downTo 7, more = "7"))
        val again = loaded.withNewest(page(30 downTo 20, more = "20"))
        assertEquals((30 downTo 20).toList(), again.cursors)
        assertEquals("20", again.more)
    }

    @Test
    fun anEntryIsThereOnce() {
        val loaded = Timeline().withNewest(page(9 downTo 7, more = "7")).withOlder(page(8 downTo 5))
        assertEquals((9 downTo 5).toList(), loaded.cursors)
    }

    @Test
    fun saysThatTheLogBeganLaterOnlyAtItsEnd() {
        val first = Timeline().withNewest(page(9 downTo 7, more = "7", isStartCut = true))
        assertFalse(first.isCut)
        assertTrue(first.withOlder(page(6 downTo 4, isStartCut = true)).isCut)
    }

    @Test
    fun aStateLastsUntilTheNextOne() {
        val entries = listOf(entry(9), entry(8, ActivityKind.Notice), entry(5), entry(3, ActivityKind.Start))
        val rows = Timeline(entries).rows(ZoneOffset.UTC).filterIsInstance<Timeline.Row.Entry>()
        // The first goes on, and neither a notice nor a start has a length.
        assertEquals(listOf(null, null, 240L, null), rows.map { it.lasted })
    }

    @Test
    fun aDayIsThatOfTheTimeZone() {
        val entries = listOf(entry(60), entry(0))
        val days = { zone: ZoneOffset -> Timeline(entries).rows(zone).filterIsInstance<Timeline.Row.Day>().map { it.day } }
        assertEquals(listOf(LocalDate.of(2026, 12, 1)), days(ZoneOffset.UTC))
        // Noon and one o'clock are on both sides of midnight there.
        assertEquals(listOf(LocalDate.of(2026, 12, 2), LocalDate.of(2026, 12, 1)), days(ZoneOffset.ofHoursMinutes(11, 30)))
    }
}
