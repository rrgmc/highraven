package com.rangelreale.highraven.meaning

import java.time.Instant
import java.time.ZoneOffset
import kotlin.math.roundToInt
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

    /** The rules are in tests/cases/timeline.json. Only what a phone has besides is tested here. */
    @Test
    fun noTwoRowsHaveTheSameKey() {
        val entries = listOf(60, -1441, 10).map { entry(it).copy(isMyPrompt = true) } + entry(0, ActivityKind.Start)
        val rows = Timeline(entries).rows(ZoneOffset.UTC)
        // The clock was set back in between.
        assertEquals(3, rows.count { it is Timeline.Row.Day })
        assertEquals(rows.size, rows.map { it.key }.toSet().size)
    }

    @Test
    fun aSpellThatGoesOnEndsWithTheDay() {
        val day = Timeline(listOf(entry(0))).rows(ZoneOffset.UTC).first() as Timeline.Row.Day
        assertTrue(day.goesOn)
        fun end(now: Instant) = day.spellsUntil(now, ZoneOffset.UTC).last().to
        assertEquals(start.plusSeconds(60), end(start.plusSeconds(60)))
        assertEquals(Instant.parse("2026-12-02T00:00:00Z"), end(start.plusSeconds(86_400)))
        // The clock of the session's computer is ahead.
        assertEquals(start, end(start.minusSeconds(60)))
    }

    @Test
    fun aStripGivesEachSpellItsShare() {
        assertEquals(
            listOf(StripPart(0f, 74f, Spent.Working), StripPart(75f, 99f, Spent.Waiting)),
            // A gap of 1 after each, and 2 that each has at least.
            stripOf(listOf(spell(0, 216, Spent.Working), spell(216, 282, Spent.Waiting)), 100f) { 0f }.map { it.rounded() },
        )
    }

    @Test
    fun aLongRestIsOnlyItsDuration() {
        val spells = listOf(spell(0, 60, Spent.Working), spell(60, 7_260, Spent.Idle), spell(7_260, 7_320, Spent.Working))
        assertEquals(
            listOf(StripPart(0f, 39f, Spent.Working), StripPart(40f, 60f, Spent.Idle, 7_200), StripPart(60f, 99f, Spent.Working)),
            stripOf(spells, 100f) { 20f },
        )
        // No room for the text: only a gap.
        assertEquals(
            listOf(StripPart(0f, 46f, Spent.Working), StripPart(53f, 99f, Spent.Working)),
            stripOf(spells, 100f) { 60f },
        )
    }

    @Test
    fun aCrowdedStripShowsWhatTookTheMostTime() {
        val crowd = (0L until 400L).map { spell(it * 10, it * 10 + 10, if (it % 4 == 3L) Spent.Waiting else Spent.Working) }
        val parts = stripOf(crowd, 60f) { 0f }
        assertEquals(setOf(Spent.Working), parts.map { it.spent }.toSet())
        assertTrue(parts.all { it.left in 0f..60f && it.right in it.left..60f })
    }

    private fun spell(from: Long, to: Long, spent: Spent) = Spell(start.plusSeconds(from), start.plusSeconds(to), spent)

    private fun StripPart.rounded() = copy(left = left.roundToInt().toFloat(), right = right.roundToInt().toFloat())
}
