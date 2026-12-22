package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** What is written back of the settings of the hours, and how an hour reads on this device. */
class HoursTest {
    private fun json(text: String) = checkNotNull(jsonObjectOf(text))

    @Test
    fun whatIsNotKnownIsKept() {
        val stored = json(
            """
            {"filter": {"mood": {"include": ["calm"]}, "state": {"exclude": ["ended"]}}, "dashboard_filter": false,
             "columns": ["mood", "machine"], "size": {"rows": 3},
             "count": {"waiting": true, "background": true, "longest_wait_seconds": 90, "least_seconds": 60,
              "list": "longest", "naps": true}}
            """,
        )
        val settings = HoursSettings.fromJson(stored)
        assertEquals(stored, settings.toJson())

        // Also when what is known changes, or says nothing any more.
        val changed = settings.copy(filter = SessionFilter(), count = settings.count.copy(least = Duration.ofMinutes(5))).withMachine(false)
        assertEquals(
            json(
                """
                {"filter": {"mood": {"include": ["calm"]}}, "dashboard_filter": false, "size": {"rows": 3},
                 "count": {"waiting": true, "background": true, "longest_wait_seconds": 90, "least_seconds": 300,
                  "list": "longest", "naps": true}}
                """,
            ),
            changed.toJson(),
        )
        val list = settings.copy(count = settings.count.copy(list = HoursList.SummaryOrWorked)).toJson()
        assertEquals("summary", list.obj("count").text("list"))
    }

    @Test
    fun aNewOneHasTheDefaultsOfTheDesktop() {
        assertEquals(
            json("""{"count": {"waiting": false, "background": true, "longest_wait_seconds": 1800, "least_seconds": 60, "list": "worked"}}"""),
            HoursSettings().toJson(),
        )
        val shows = HoursSettings().withMachine(true)
        assertTrue(shows.showsMachine)
        assertEquals(listOf("machine"), shows.toJson().texts("columns"))
        assertFalse("columns" in shows.withMachine(false).toJson())
    }

    private fun hour(start: String) = Instant.parse(start).let { Hour(it, it.plusSeconds(3600), false, 0, 0, 0, 0, emptyList()) }

    /** The day is the collector's. Its hours are told by this device's clock, as on the desktop. */
    @Test
    fun anHourSaysItsDayWhereThatIsAnotherOneHere() {
        val day = LocalDate.of(2026, 12, 1)
        val inUtc = ZoneId.of("UTC")
        assertEquals("00:00–01:00", hour("2026-12-01T00:00:00Z").span(day, inUtc))
        assertEquals("23:00 to 00:00", hour("2026-12-01T23:00:00Z").span(day, inUtc, " to "))
        assertEquals("30 Nov 19:00–20:00", hour("2026-12-01T00:00:00Z").span(day, ZoneId.of("America/New_York")))
        assertEquals("2 Dec 04:45–05:45", hour("2026-12-01T23:00:00Z").span(day, ZoneId.of("Asia/Kathmandu")))
        assertEquals("–", Hour(null, null, false, 0, 0, 0, 0, emptyList()).span(day, inUtc))
    }

    @Test
    fun theHoursOfAChangeOfTheClocks() {
        val berlin = ZoneId.of("Europe/Berlin")
        val back = LocalDate.of(2026, 10, 25)
        // Twice the same hour of the clock.
        assertEquals("02:00–02:00", hour("2026-10-25T00:00:00Z").span(back, berlin))
        assertEquals("02:00–03:00", hour("2026-10-25T01:00:00Z").span(back, berlin))
        assertEquals("01:00–03:00", hour("2026-03-29T00:00:00Z").span(LocalDate.of(2026, 3, 29), berlin))
    }

    @Test
    fun aDayThatMakesNoSenseIsNone() {
        val day = HoursDay.fromJson(json("""{"day": "today", "today": "2026-13-01", "hours": [1, {"sessions": [2]}]}"""))
        assertNull(day.day)
        assertNull(day.today)
        assertNull(day.firstDay)
        assertEquals(2, day.hours.size)
        assertEquals(0, day.counted)
    }
}
