package com.rangelreale.highraven.ui

import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasScrollToNodeAction
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.junit4.StateRestorationTester
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performScrollToNode
import androidx.compose.ui.test.performTextReplacement
import com.rangelreale.highraven.live.HoursAnswer
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.HoursCount
import com.rangelreale.highraven.meaning.HoursDay
import com.rangelreale.highraven.meaning.HoursList
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.HoursSettings
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.time.Duration
import java.time.LocalDate
import java.util.TimeZone
import kotlinx.coroutines.awaitCancellation
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
// Wider than this, Robolectric never comes to rest while a dialog has a text field with the focus.
@Config(qualifiers = "w320dp-h891dp")
class HoursViewTest {
    @get:Rule
    val compose = createComposeRule()

    private val sample = SampleBoard()
    private var board by mutableStateOf(SampleBoard.connected)
    private var views by mutableStateOf(Views())
    private var now by mutableStateOf(SampleBoard.now)
    private val restoration = StateRestorationTester(compose)
    private val opened = mutableListOf<String>()
    private val asked = mutableListOf<HoursRequest>()
    private var answer: suspend (HoursRequest) -> HoursAnswer = { HoursAnswer.Here(SampleBoard.someHours) }
    private val zone = TimeZone.getDefault()

    @Before
    fun setUp() {
        TimeZone.setDefault(TimeZone.getTimeZone("UTC"))
        sample.days = {
            asked += it
            answer(it)
        }
    }

    @After
    fun tearDown() = TimeZone.setDefault(zone)

    private fun show(settings: HoursSettings = HoursSettings()) {
        views = Views(listOf(View("a", "Mine", "hours", settings.toJson()), View("b", "All", View.SESSIONS)))
        val types = viewTypesOf(sample)
        restoration.setContent {
            CompositionLocalProvider(LocalClock provides { now }) {
                HighRavenTheme {
                    val actions = ShellActions(onOpen = { opened += it.id }, onViews = { how -> views = how(views) })
                    Shell(board, actions, views = views, look = rememberLook(), types = types)
                }
            }
        }
        compose.onNodeWithText("Views").performClick()
        compose.waitForIdle()
    }

    private val settings get() = HoursSettings.fromJson(views.views[0].settings)

    private fun text(text: String) = compose.onNodeWithText(text, substring = true, useUnmergedTree = true)
    private fun none(text: String) = compose.onAllNodesWithText(text, substring = true).assertCountEquals(0)
    private fun button(name: String) = compose.onNodeWithContentDescription(name)
    private fun formTab(name: String) =
        compose.onNode(hasText(name) and SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Tab)).performScrollTo()

    private fun row(text: String) = compose.onNode(hasText(text) and hasClickAction()).performScrollTo()
    private fun tab(name: String) = compose.onNode(hasText(name) and SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Tab))

    /** A day with one session of an hour from [at] on. */
    private fun day(day: String, minutes: Int = 10, at: Int = 9, today: String = "2026-12-01", first: String = "2026-11-24") =
        HoursDay.fromJson(
            checkNotNull(
                jsonObjectOf(
                    """
                    {"day": "$day", "today": "$today", "first_day": "$first", "hours": [
                      {"start": "${day}T%02d:00:00Z", "end": "${day}T%02d:00:00Z", "counted_seconds": ${minutes * 60},
                       "sessions": [{"session": "old:1", "title": "On $day", "counted_seconds": ${minutes * 60},
                        "worked_seconds": ${minutes * 60}}]}]}
                    """.format(java.util.Locale.ROOT, at, at + 1),
                ),
            ),
        )

    private fun empty(day: String = "2026-12-01") = HoursAnswer.Here(day(day).copy(hours = emptyList()))

    @Test
    fun showsTheDayAsItWasCounted() {
        show()
        compose.onNodeWithText("Today").assertIsDisplayed()
        text("1 h 30 min worked").assertIsDisplayed()
        text("Working, of all sessions together").assertIsDisplayed()
        compose.onNodeWithContentDescription("11:00 to 12:00", useUnmergedTree = true).assertIsDisplayed()
        text("1 h 15 min").assertIsDisplayed()
        text("2 ended").assertIsDisplayed()
        text("1 possibly stuck").assertIsDisplayed()
        // The one of the digest with its state then, the other without. The project has no owner here.
        text("The field finds old orders too").assertIsDisplayed()
        compose.onNodeWithContentDescription("Needs input at the end of the hour, shop", useUnmergedTree = true).assertIsDisplayed()
        text("Needs input · shop").assertIsDisplayed()
        none("laptop")
        none("Nothing")

        compose.onNodeWithText("Write the install steps", substring = true).performClick()
        assertEquals(listOf("codex:3"), opened)
        assertEquals(listOf(HoursRequest(null, SessionFilter(), HoursCount())), asked)
    }

    @Test
    fun aSessionThatTheBoardDoesNotHaveOpensToo() {
        answer = { HoursAnswer.Here(day("2026-12-01")) }
        show()
        compose.onNodeWithText("On 2026-12-01").performClick()
        assertEquals(listOf("old:1"), opened)
    }

    @Test
    fun theTimesOfAnHourSayWhatCounts() {
        show(HoursSettings(count = HoursCount(background = false)))
        val heading = compose.onNode(hasText("1 h 15 min") and hasClickAction())
        assertEquals("Show the times of its sessions", heading.fetchSemanticsNode().config[SemanticsActions.OnClick].label)
        heading.performClick()
        text("11:00–12:00: 1 h 15 min").assertExists()
        text("Working, not while only subagents or its own tasks run, of the sessions it lists, together").assertExists()
        text("Working: 50 min, of it 30 min counted, and 20 min while only subagents or its own tasks ran, not counted").assertExists()
        text("Waiting for my answer: 8 min, not counted").assertExists()
        text("Idle: 10 min, not counted").assertExists()
    }

    @Test
    fun aWaitThatCountsSaysItsLimit() {
        show(HoursSettings(count = HoursCount(waiting = true)))
        text("1 h 30 min worked or waiting").assertIsDisplayed()
        compose.onNode(hasText("1 h 15 min") and hasClickAction()).performClick()
        text("Waiting for my answer: 8 min, counted, a wait for 30 min at most").assertExists()
        text("Working: 50 min, counted, of it 20 min while only subagents or its own tasks ran").assertExists()
    }

    @Test
    fun oneGoesFromDayToDay() {
        answer = { HoursAnswer.Here(day("${it.day ?: "2026-12-01"}")) }
        show()
        button("The day after").assertIsNotEnabled()
        button("The day before").performClick()
        compose.onNodeWithText("Yesterday").assertIsDisplayed()
        text("On 2026-11-30").assertIsDisplayed()
        button("The day before").performClick()
        compose.onNodeWithText("Sunday 29 November").assertIsDisplayed()
        // It is there when the device is turned.
        restoration.emulateSavedInstanceStateRestore()
        compose.onNodeWithText("Sunday 29 November").performClick()
        compose.onNodeWithText("Tuesday 24 November").performScrollTo().performClick()
        text("On 2026-11-24").assertIsDisplayed()
        button("The day before").assertIsNotEnabled()
        button("Back to today").performClick()
        text("On 2026-12-01").assertIsDisplayed()
        assertEquals("today as such, so that it goes on at midnight", null, asked.last().day)
        compose.onAllNodesWithText("Back to today").assertCountEquals(0)

        button("The day before").performClick()
        button("The day after").performClick()
        compose.waitForIdle()
        assertEquals(null, asked.last().day)
    }

    @Test
    fun midnightPassesWhileItShows() {
        var today = "2026-12-01"
        answer = { HoursAnswer.Here(day("${it.day ?: today}", today = today)) }
        show()
        text("On 2026-12-01").assertIsDisplayed()
        today = "2026-12-02"
        compose.mainClock.advanceTimeBy(30_100)
        compose.waitForIdle()
        text("On 2026-12-02").assertIsDisplayed()
        compose.onNodeWithText("Today").assertIsDisplayed()

        button("The day before").performClick()
        compose.onNodeWithText("Yesterday").assertIsDisplayed()
        today = "2026-12-03"
        sample.activity.tryEmit(Unit) // of the new hour
        compose.mainClock.advanceTimeBy(1_100)
        compose.waitForIdle()
        compose.onNodeWithText("Tuesday 1 December").assertIsDisplayed()
        text("On 2026-12-01").assertIsDisplayed()
    }

    @Test
    fun onlyTheTabThatShowsAsks() {
        show()
        assertEquals(1, asked.size)
        tab("All").performClick()
        compose.waitForIdle()
        compose.mainClock.advanceTimeBy(120_000)
        sample.activity.tryEmit(Unit)
        compose.waitForIdle()
        val before = asked.size
        compose.mainClock.advanceTimeBy(120_000)
        assertEquals(before, asked.size)
        // What it had is there at once.
        answer = { awaitCancellation() }
        tab("Mine").performClick()
        compose.waitForIdle()
        text("1 h 30 min worked").assertIsDisplayed()
        assertEquals(before + 1, asked.size)
    }

    @Test
    fun loadingAndAFailureAreSaid() {
        answer = { awaitCancellation() }
        show()
        compose.mainClock.advanceTimeBy(500)
        compose.onNodeWithText("Loading…").assertIsDisplayed()
        none("worked")
        button("The day before").assertIsNotEnabled()
        compose.runOnIdle { board = board.copy(dataAt = SampleBoard.now.plusSeconds(5)) }
        answer = { HoursAnswer.NoAnswer }
        compose.runOnIdle { board = board.copy(dataAt = SampleBoard.now.plusSeconds(6)) }
        compose.onNodeWithText("Home did not answer for the hours.").assertIsDisplayed()
        answer = { HoursAnswer.Refused }
        compose.onNodeWithText("Try again").performClick()
        compose.onNodeWithText("Home could not give the hours.").assertIsDisplayed()
        answer = { HoursAnswer.Here(SampleBoard.someHours) }
        compose.onNodeWithText("Try again").performClick()
        text("1 h 30 min worked").assertIsDisplayed()
        none("Try again")

        // One that fails later leaves what was there, and says so.
        answer = { HoursAnswer.NoAnswer }
        now = now.plusSeconds(600)
        sample.activity.tryEmit(Unit)
        compose.mainClock.advanceTimeBy(1_100)
        compose.waitForIdle()
        compose.onNodeWithText("Home did not answer for the hours. These hours are from 12:00.").assertIsDisplayed()
        text("1 h 30 min worked").assertIsDisplayed()
    }

    @Test
    fun withoutAConnectionTheOldOnesStayAndNothingIsAsked() {
        show()
        val before = asked.size
        now = now.plusSeconds(900)
        board = SampleBoard.with(Link.Trying(SampleBoard.now))
        compose.waitForIdle()
        text("1 h 30 min worked").assertIsDisplayed()
        compose.onNodeWithText("These hours are from 12:00.").assertIsDisplayed()
        compose.onNodeWithText("Today").assertIsDisplayed()
        button("The day before").performClick()
        compose.onNodeWithText("The hours of this day were not loaded. They show once Home answers.").assertIsDisplayed()
        button("Back to today").performClick()
        compose.mainClock.advanceTimeBy(60_000)
        assertEquals(before, asked.size)
        // By the next day, "Today" would be wrong.
        now = now.plus(Duration.ofDays(1))
        board = board.copy(dataAt = now)
        compose.onNodeWithText("Tuesday 1 December").assertIsDisplayed()
        board = SampleBoard.connected.copy(dataAt = now)
        compose.waitForIdle()
        assertEquals(before + 1, asked.size)
    }

    @Test
    fun anotherCollectorShowsItsOwn() {
        show()
        button("The day before").performClick()
        answer = { awaitCancellation() }
        val other = checkNotNull(Fingerprint.fromText("fedcba9876543210".repeat(4)))
        board = board.copy(collector = board.collector?.copy(fingerprint = other, name = "Office"))
        compose.waitForIdle()
        none("worked")
        assertEquals(null, asked.last().day)
    }

    @Test
    fun anEmptyDaySaysWhy() {
        answer = { empty() }
        show()
        compose.onNodeWithText("Nothing happened on this day").assertIsDisplayed()
        none("Change the filter…")
        text("0 min worked").assertIsDisplayed()
        val filter = SessionFilter(category = SessionFilter.Field(include = listOf("Garden")))
        views = views.changed("a") { it.copy(settings = HoursSettings(filter).toJson()) }
        compose.onNodeWithText("Nothing on this day passes the filter").assertIsDisplayed()
        compose.onNodeWithText("Home has no category “Garden”.").assertIsDisplayed()
        assertEquals(filter, asked.last().filter)
        compose.onNodeWithText("Change the filter…").performClick()
        compose.onNodeWithText("Filter and time").assertIsDisplayed()
    }

    /** Its filter is the collector's, as on the desktop. */
    @Test
    fun theSearchLeavesThemAloneAndSaysSo() {
        show()
        button("Search").performClick()
        none("The search does not look")
        compose.onNode(hasSetTextAction()).performTextReplacement("nothing has this")
        compose.onNodeWithText("The search does not look in the hours. Their filter does.").assertIsDisplayed()
        text("1 h 30 min worked").assertIsDisplayed()
        text("Speed up the tests").assertIsDisplayed()
        assertEquals(1, asked.size)
    }

    @Test
    fun theFormHasTheSettingsOfTheDesktop() {
        show()
        button("Filter and time").performClick()
        compose.onNodeWithText("Today: 1 h 30 min worked").assertIsDisplayed()
        formTab("Project and machine").performClick()
        row("desk").performClick()
        assertEquals(listOf("desk"), settings.filter.machine.include)
        formTab("View").performClick()
        row("Show the machine").assertIsOff().performClick()
        assertTrue(settings.showsMachine)

        formTab("Time").performClick()
        row("Longest wait").assertIsNotEnabled()
        choose("Count", "Working and waiting for my answer")
        assertTrue(settings.count.waiting)
        compose.onNodeWithText("Today: 1 h 30 min worked or waiting").assertIsDisplayed()
        row("Longest wait").assertIsEnabled()
        minutes("Longest wait", "1441", isTaken = false)
        minutes("Longest wait", "", isTaken = false)
        minutes("Longest wait", "7", isTaken = true)
        assertEquals(Duration.ofMinutes(7), settings.count.longestWait)
        minutes("Longest wait", "0", isTaken = true)
        assertEquals(Duration.ZERO, settings.count.longestWait)
        row("Longest wait")
        compose.onNodeWithText("No limit").assertIsDisplayed()
        row("Count the time while only its subagents or its own tasks run as working").assertIsOn().performClick()
        assertFalse(settings.count.background)
        choose("An hour lists", "Those whose summary changed, and those that worked")
        assertEquals(HoursList.SummaryOrWorked, settings.count.list)
        minutes("Least time in the hour", "61", isTaken = false)
        minutes("Least time in the hour", "15", isTaken = true)
        assertEquals(Duration.ofMinutes(15), settings.count.least)

        button("Back").performClick()
        compose.waitForIdle()
        assertEquals(HoursRequest(null, settings.filter, settings.count), asked.last())
        text("shop · laptop").assertIsDisplayed()
    }

    private fun choose(row: String, choice: String) {
        row(row).performClick()
        compose.onNode(hasText(choice) and SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Not chosen")).performClick()
    }

    private fun minutes(row: String, minutes: String, isTaken: Boolean) {
        row(row).performClick()
        compose.onNode(hasSetTextAction()).performTextReplacement(minutes)
        val done = compose.onNode(hasText("Done") and hasClickAction() and hasAnyAncestor(isDialog()))
        if (isTaken) {
            done.performClick()
        } else {
            done.assertIsNotEnabled()
            compose.onNode(hasText("Cancel") and hasClickAction()).performClick()
        }
    }

    @Test
    fun anHourOfAnotherZoneSaysItsDayHere() {
        TimeZone.setDefault(TimeZone.getTimeZone("America/New_York"))
        answer = { HoursAnswer.Here(day("2026-12-01", at = 2)) }
        show()
        text("30 Nov 21:00–22:00").assertIsDisplayed()
        compose.onNodeWithText("Today").assertIsDisplayed()
    }

    /** A phone on its side with the largest text has little more than the day's own line. */
    @Test
    @Config(qualifiers = "w891dp-h360dp-land", fontScale = 2f)
    fun theHoursAreReachedOnALowScreen() {
        show(HoursSettings(count = HoursCount(waiting = true)))
        compose.onNode(hasScrollToNodeAction() and hasAnyAncestor(hasScrollToNodeAction()))
            .performScrollToNode(hasText("Write the install steps", substring = true))
        text("Write the install steps").assertIsDisplayed()
        compose.onNodeWithText("Today").assertIsDisplayed()
    }

    @Test
    @Config(fontScale = 2f)
    fun everythingIsReachedWithLargeText() {
        answer = { if (it.day == null) HoursAnswer.Here(SampleBoard.someHours) else HoursAnswer.Here(day("${it.day}")) }
        show()
        compose.onNode(hasScrollToNodeAction() and hasAnyAncestor(hasScrollToNodeAction()))
            .performScrollToNode(hasText("Write the install steps", substring = true))
        text("Write the install steps").assertIsDisplayed()
        button("The day before").assertIsDisplayed().performClick()
        button("Back to today").assertIsDisplayed()
        compose.onNodeWithText("Yesterday").performClick()
        compose.onNodeWithText("Tuesday 24 November").performScrollTo().performClick()
        compose.waitForIdle()
        assertEquals(LocalDate.of(2026, 11, 24), asked.last().day)
    }
}
