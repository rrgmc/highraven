package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.notices.NoticeText
import java.time.Duration
import java.time.Instant
import java.time.ZoneOffset
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class FeedTest {
    private val start = Instant.parse("2026-12-01T10:00:00Z")

    private fun entry(number: Int, kind: ActivityKind = ActivityKind.Summary) =
        Activity("$number", start.plusSeconds(number * 60L), kind, sessionId = "claude:1")

    private fun page(numbers: IntProgression, more: String = "") = ActivityPage(numbers.map { entry(it) }, more)

    private val Feed.cursors get() = entries.map { it.cursor.toInt() }
    private val loaded = Feed().withNewest(page(9 downTo 7, "7")).withOlder(page(6 downTo 4, "4"))

    @Test
    fun whatIsOlderStaysBelowTheNewestPage() {
        val next = loaded.withNewest(page(10 downTo 8, "8"))
        assertEquals((10 downTo 4).toList() to "4", next.cursors to next.more)
    }

    /** A late event writes the entries of its session anew. */
    @Test
    fun whatTheNewestPageDoesNotHaveAnyMoreIsGone() {
        val next = loaded.withNewest(ActivityPage(listOf(entry(9), entry(7)), "7"))
        assertEquals(listOf(9, 7, 6, 5, 4), next.cursors)
    }

    @Test
    fun theListBeginsAnewWhenTheTwoDoNotMeet() {
        val next = loaded.withNewest(page(20 downTo 18, "18"))
        assertEquals((20 downTo 18).toList() to "18", next.cursors to next.more)
        // This page is all that there is.
        assertEquals(listOf(9, 8), loaded.withNewest(page(9 downTo 8)).cursors)
        assertEquals(emptyList<Int>(), loaded.withNewest(ActivityPage()).cursors)
    }

    @Test
    fun atTheTopOnlyTheNewestPageIsKept() {
        val next = loaded.withNewest(page(9 downTo 7, "7"), cut = true)
        assertEquals((9 downTo 7).toList() to "7", next.cursors to next.more)
    }

    @Test
    fun anEntryIsThereOnce() {
        val next = Feed().withNewest(page(9 downTo 7, "7")).withOlder(page(8 downTo 5))
        assertEquals((9 downTo 5).toList() to "", next.cursors to next.more)
    }

    @Test
    fun itHoldsOnlySoMuch() {
        val most = Feed.MOST
        val full = Feed().withNewest(page(most downTo 1, "1"))
        assertTrue(full.isFull)
        val next = full.withNewest(page(most + 10 downTo most, "$most"))
        assertEquals(most, next.entries.size)
        // The next page would go on from its last one.
        assertEquals("11", next.more)
    }

    @Test
    fun aDayThatComesTwiceHasTwoKeys() {
        val entries = listOf(entry(2), entry(-900), entry(1))
        val rows = Feed(entries).rows(ZoneOffset.UTC, onlyNotices = false)
        assertEquals(6, rows.size)
        assertEquals(6, rows.map { it.key }.toSet().size)
    }

    private fun rows(vararg numbers: Int): List<Feed.Row> = numbers.map { Feed.Row.Entry(entry(it), null) }

    @Test
    fun onlyMoreAtTheEndComesInDuringAScroll() {
        assertTrue(rows(3, 2, 1).goesOnFrom(rows(3, 2)))
        assertFalse(rows(4, 3, 2).goesOnFrom(rows(3, 2)))
        assertFalse(rows(3).goesOnFrom(rows(3, 2)))
    }

    @Test
    fun theNextRowTakesThePlaceOfOneThatWent() {
        val before = rows(5, 4, 3, 2, 1)
        assertNull("it is still there", placeIn(before, rows(6, 5, 4, 3), 2))
        assertEquals(3, placeIn(before, rows(6, 5, 4, 2, 1), 2))
        assertEquals("nothing after it", 1, placeIn(before, rows(6, 5), 2))
        assertNull(placeIn(before, emptyList(), 2))
        assertNull(placeIn(before, rows(6), 9))
    }

    @Test
    fun theStateOfALine() {
        fun text(entry: Activity, worked: Long? = null) = Texts.feed(Feed.Row.Entry(entry, worked), ZoneOffset.UTC)
        val done = Activity(kind = ActivityKind.State, state = SessionState.Finished, from = SessionState.Working)
        assertEquals("Idle", text(done))
        assertEquals("Idle after 2 min", text(done, 120))
        val quiet = done.copy(from = SessionState.Background, detail = "quiet")
        assertEquals("Idle: its work in the background went quiet", text(quiet, 120))
        // What asks for me stands alone in its badge.
        assertEquals("Needs input", text(done.copy(state = SessionState.NeedsInput), 120))
        assertEquals("Possibly stuck", text(Activity(kind = ActivityKind.Stuck)))
    }

    /** The plan itself never leaves its computer. */
    @Test
    fun aFinishedTurnThatWasNotified() {
        val told = Activity.fromJson(json("""{"cursor": "1", "session": "claude:1", "kind": "notice", "detail": "turn_finished"}"""))
        assertEquals("Notified: turn finished", Texts.activity(told, ZoneOffset.UTC))
        assertEquals("Turn finished", NoticeText.state("turn_finished"))
    }

    @Test
    fun aPlanIsSaidToWait() {
        assertEquals("Plan to approve", Activity(kind = ActivityKind.Notice, reason = "plan").longText)
        assertEquals("Which one?", Activity(kind = ActivityKind.Notice, reason = "question", question = "Which one?").longText)
    }

    private fun json(text: String) = checkNotNull(jsonObjectOf(text))

    @Test
    fun theSettingsAreTheDesktopsAndKeepWhatIsNotKnown() {
        assertEquals(NoJson, FeedSettings().toJson())
        val stored = json(
            """{"filter": {"mood": {"include": ["calm"]}}, "dashboard_filter": false, "count": 5, "columns": ["mood", "machine"], "size": 3}""",
        )
        val settings = FeedSettings.fromJson(stored)
        assertEquals(listOf(GroupLevel.Machine), settings.columns)
        assertEquals(stored, settings.toJson())
        val filtered = settings.copy(filter = SessionFilter(maxAge = Duration.ofHours(1)))
        assertEquals(stored["columns"], filtered.toJson()["columns"])
        assertEquals(json("""{"mood": {"include": ["calm"]}, "max_age_seconds": 3600}"""), filtered.toJson()["filter"])
        // The desktop's order, whatever came first.
        val both = settings.withColumn(GroupLevel.Account, true)
        assertEquals(json("""{"c": ["machine", "account"]}""")["c"], both.toJson()["columns"])
        val none = both.withColumn(GroupLevel.Machine, false).withColumn(GroupLevel.Account, false)
        assertEquals(stored - "columns", none.toJson().toMap())
    }

    @Test
    fun theFilterIsSentAsTheDesktopSendsIt() {
        assertEquals(emptyMap<String, String>(), FeedQuery().parameters)
        assertEquals(mapOf("kind" to "notice"), FeedQuery(onlyNotices = true).parameters)
        // What only a newer version knows is for the view alone: this one could not say that it filters by it.
        val filter = SessionFilter.fromJson(json("""{"mood": {"include": ["calm"]}, "project": {"exclude": ["example/shop"]}}"""))
        assertEquals(mapOf("filter" to """{"project":{"exclude":["example/shop"]}}"""), FeedQuery(filter).parameters)
    }
}
