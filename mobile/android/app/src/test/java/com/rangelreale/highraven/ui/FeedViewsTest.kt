package com.rangelreale.highraven.ui

import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isHeading
import androidx.compose.ui.test.junit4.StateRestorationTester
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performScrollToIndex
import androidx.compose.ui.test.performScrollToNode
import androidx.compose.ui.test.performTextInput
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.meaning.Activity
import com.rangelreale.highraven.meaning.ActivityKind
import com.rangelreale.highraven.meaning.ActivityPage
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.FeedSettings
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.NoJson
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.time.Instant
import java.util.TimeZone
import java.util.concurrent.CopyOnWriteArrayList
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w320dp-h891dp")
class FeedViewsTest {
    @get:Rule
    val compose = createComposeRule()

    private val sample = SampleBoard()
    private var views by mutableStateOf(Views())
    private val opened = mutableListOf<String>()
    private val asked = CopyOnWriteArrayList<Triple<FeedQuery, String, Int>>()
    private val restoration = StateRestorationTester(compose)
    private val zone = TimeZone.getDefault()

    @Volatile
    private var entries = emptyList<Activity>()

    @Volatile
    private var answers = true

    @Before
    fun prepare() {
        TimeZone.setDefault(TimeZone.getTimeZone("UTC"))
        sample.feeds = { query, before, limit ->
            asked += Triple(query, before, limit)
            val from = if (before.isEmpty()) 0 else entries.indexOfFirst { it.cursor == before } + 1
            val page = entries.drop(from).take(limit)
            ActivityPage(page, if (from + page.size < entries.size) page.last().cursor else "").takeIf { answers }
        }
    }

    @After
    fun setBack() = TimeZone.setDefault(zone)

    private fun view(type: String, settings: String = "{}") = View(type, "My $type", type, checkNotNull(jsonObjectOf(settings)))

    private fun show(vararg shown: View) {
        views = Views(shown.toList())
        val types = viewTypesOf(sample)
        restoration.setContent {
            val board by sample.state.collectAsState()
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
                HighRavenTheme {
                    val actions = ShellActions(onOpen = { opened += it.id }, onViews = { how -> views = how(views) })
                    Shell(board, actions, views = views, look = rememberLook(), types = types)
                }
            }
        }
        compose.onNodeWithText("Views").performClick()
        compose.waitForIdle()
    }

    /** One of them is a minute older than the one with the number after it. */
    private fun entry(number: Int, change: Activity.() -> Activity = { this }) = Activity(
        cursor = "$number",
        time = Instant.parse("2026-12-01T00:00:00Z").plusSeconds(number * 60L),
        kind = ActivityKind.Start,
        state = SessionState.Idle,
        sessionId = "claude:$number",
        title = "Session $number",
        project = "example/shop",
        machine = "laptop",
        account = "work",
    ).change()

    private fun happen(vararg more: Activity) {
        entries = more.toList() + entries
        compose.runOnIdle { sample.activity.tryEmit(Unit) }
        // The rest between two requests.
        compose.mainClock.advanceTimeBy(5000)
        compose.waitForIdle()
    }

    /** The rows, and not the tabs. */
    private val list = SemanticsMatcher("the list") {
        SemanticsActions.ScrollToIndex in it.config && SemanticsProperties.VerticalScrollAxisRange in it.config
    }

    private fun scrollTo(text: String) = compose.onNode(list).performScrollToNode(hasText(text))

    private fun isThere(text: String) = compose.onAllNodesWithText(text, substring = true).fetchSemanticsNodes().isNotEmpty()

    @Test
    fun theActivityHasALineForEachTurnBelowItsDay() {
        fun turn(number: Int, state: SessionState, from: SessionState) =
            entry(number) { copy(kind = ActivityKind.State, state = state, from = from, sessionId = "claude:a", title = "Add a cart") }
        entries = listOf(
            entry(20) { copy(kind = ActivityKind.Notice, detail = "needs_input", reason = "plan", title = "Plan it") },
            turn(12, SessionState.Ready, SessionState.Working),
            turn(10, SessionState.Working, SessionState.Ready),
            entry(-10) { copy(title = "") },
        )
        show(view("activity"))
        compose.onNode(hasText("Today") and isHeading()).assertIsDisplayed()
        compose.onNode(hasText("Yesterday") and isHeading()).assertIsDisplayed()
        // TalkBack reads a line as a whole, and says what a tap does.
        val line = compose.onNode(hasText("Add a cart") and hasClickAction())
        line.assertTextContains("Idle after 2 min").assertTextContains("shop").assertTextContains("00:12")
        assertEquals("Open the details", line.fetchSemanticsNode().config[SemanticsActions.OnClick].label)
        compose.onAllNodesWithText("Working", substring = true).assertCountEquals(0)
        compose.onNodeWithText("(no title)").assertIsDisplayed()
        compose.onNodeWithText("Plan to approve").assertIsDisplayed()
        line.performClick()
        // The board does not have this one, as it has no archived session.
        assertEquals(listOf("claude:a"), opened)
    }

    @Test
    fun theNotificationsHaveTheNoticesAlone() {
        entries = listOf(
            entry(3) { copy(kind = ActivityKind.Notice, detail = "may_need_input", isInferred = true, question = "Which one?") },
            entry(2),
            entry(1) { copy(kind = ActivityKind.Notice, detail = "pr_merged") },
        )
        show(view("notifications", """{"columns": ["machine", "account"], "filter": {"project": {"include": ["example/shop"]}}}"""))
        compose.onNode(hasText("Session 3") and hasClickAction()).assertTextContains("Which one?").assertTextContains("shop · laptop · work")
        compose.onNode(hasContentDescription("May need input, a guess")).assertExists()
        compose.onNodeWithText("Merged").assertIsDisplayed()
        // An old collector sends the others too.
        compose.onAllNodesWithText("Session 2").assertCountEquals(0)
        assertEquals(
            FeedQuery(SessionFilter(project = SessionFilter.Field(include = listOf("example/shop"))), onlyNotices = true) to 100,
            asked.first().let { it.first to it.third },
        )
    }

    @Test
    fun olderPagesComeByThemselvesAndNewsKeepThePlace() {
        entries = (250 downTo 1).map { entry(it) }
        show(view("activity"))
        assertEquals("only what is near", 1, asked.size)
        happen(entry(251))
        compose.onNodeWithText("Session 251").assertIsDisplayed()
        scrollTo("Session 160")
        compose.waitForIdle()
        scrollTo("Session 90")
        compose.waitForIdle()
        assertEquals(listOf("152"), asked.map { it.second }.filter { it.isNotEmpty() })
        val before = compose.onNodeWithText("Session 90").fetchSemanticsNode().boundsInRoot
        happen(entry(254), entry(253), entry(252))
        assertEquals("" to 200, asked.last().let { it.second to it.third })
        assertEquals(before, compose.onNodeWithText("Session 90").fetchSemanticsNode().boundsInRoot)
        // Another process, or a turn of the device, goes back to it.
        restoration.emulateSavedInstanceStateRestore()
        compose.onNodeWithText("Session 90").assertExists()
        scrollTo("Session 1")
        compose.onNodeWithText("Session 1").assertIsDisplayed()
    }

    /** The line that says a session works goes when its turn ends, and may be the first that shows. */
    @Test
    fun thePlaceStaysWhenItsLineGoes() {
        val works = entry(200) { copy(kind = ActivityKind.State, state = SessionState.Working, sessionId = "claude:a", title = "It works") }
        entries = (201..240).reversed().map { entry(it) } + works + (199 downTo 100).map { entry(it) }
        show(view("activity"))
        // Below the top, the day and the forty before it.
        compose.onNode(list).performScrollToIndex(42)
        compose.waitForIdle()
        compose.onNodeWithText("It works").assertIsDisplayed()
        val top = compose.onNode(hasText("It works") and hasClickAction()).fetchSemanticsNode().boundsInRoot.top
        happen(entry(241) { copy(kind = ActivityKind.State, state = SessionState.Ready, from = SessionState.Working, sessionId = "claude:a") })
        compose.onAllNodesWithText("It works").assertCountEquals(0)
        assertEquals(top, compose.onNode(hasText("Session 199") and hasClickAction()).fetchSemanticsNode().boundsInRoot.top, 1f)
    }

    @Test
    fun aTabThatDoesNotShowAsksForNothing() {
        entries = listOf(entry(1))
        show(View("s", "Sessions of mine", View.SESSIONS, NoJson), view("activity"))
        happen(entry(2))
        assertEquals(0, asked.size)
        compose.onNodeWithText("My activity").performClick()
        compose.waitForIdle()
        compose.onNodeWithText("Session 2").assertIsDisplayed()
        val count = asked.size
        compose.onNodeWithText("Now").performClick()
        compose.waitForIdle()
        happen(entry(3))
        assertEquals(count, asked.size)
    }

    @Test
    fun anEmptyListSaysWhy() {
        show(view("activity"), view("notifications", """{"filter": {"category": {"include": ["Client work"]}}}"""))
        compose.onNodeWithText("Nothing happened yet").assertIsDisplayed()
        compose.onNodeWithText("My notifications").performClick()
        compose.waitForIdle()
        compose.onNodeWithText("The filter of this view lets nothing through.").assertIsDisplayed()
        assertTrue(isThere("Client work"))
        compose.onNodeWithText("Change the filter…").performClick()
        compose.onNodeWithText("Filter and view").assertIsDisplayed()
        compose.onNodeWithText("Clear the filter").performScrollTo().performClick()
        compose.onNodeWithContentDescription("Back").performClick()
        compose.waitForIdle()
        compose.onNodeWithText("No notifications yet").assertIsDisplayed()
    }

    @Test
    fun aRequestThatFailedCanBeTriedAgain() {
        answers = false
        entries = (250 downTo 1).map { entry(it) }
        show(view("activity"))
        compose.onNodeWithText("Home did not say what happened.").assertIsDisplayed()
        answers = true
        tryAgain()
        compose.onNodeWithText("Session 250").assertIsDisplayed()
        answers = false
        happen(entry(251))
        compose.onNodeWithText("This may be out of date", substring = true).assertExists()
        compose.onNodeWithText("Session 250").assertExists()
        answers = true
        tryAgain()
        compose.onNodeWithText("Session 251").assertIsDisplayed()
        compose.onAllNodesWithText("Try again").assertCountEquals(0)
        answers = false
        scrollTo("What is older could not be loaded.")
        answers = true
        tryAgain()
        scrollTo("Session 1")
    }

    private fun tryAgain() {
        compose.onNodeWithText("Try again").performClick()
        compose.mainClock.advanceTimeBy(5000)
        compose.waitForIdle()
    }

    @Test
    fun withoutAConnectionTheLastListStays() {
        entries = (250 downTo 1).map { entry(it) }
        show(view("activity"), view("notifications"))
        compose.runOnIdle { sample.state.value = offline }
        compose.onNodeWithText("Session 250").assertIsDisplayed()
        scrollTo("What is older shows once Home answers.")
        compose.onNodeWithText("My notifications").performClick()
        compose.waitForIdle()
        compose.onNodeWithText("This list shows once Home answers.").assertIsDisplayed()
        entries = listOf(entry(300) { copy(kind = ActivityKind.Notice, detail = "error") }) + entries
        compose.runOnIdle { sample.state.value = SampleBoard.connected }
        compose.mainClock.advanceTimeBy(5000)
        compose.waitForIdle()
        compose.onNodeWithText("Session 300").assertIsDisplayed()
    }

    private val offline: BoardState = SampleBoard.with(Link.Trying(SampleBoard.now))

    private fun formTab(name: String) =
        compose.onNode(hasText(name) and SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Tab)).performScrollTo()

    /** As on the desktop, whose search leaves these panels alone. */
    @Test
    fun theSearchLeavesTheListAlone() {
        entries = listOf(entry(1))
        show(view("activity"))
        compose.onNodeWithContentDescription("Search").performClick()
        compose.onNode(hasSetTextAction()).performTextInput("something else")
        compose.onNodeWithText("The search does not reach this list. It shows everything.").assertIsDisplayed()
        compose.onNodeWithText("Session 1").assertIsDisplayed()
    }

    @Test
    @Config(fontScale = 2f)
    fun theFormHasEverySettingWithLargeText() {
        entries = listOf(entry(1))
        show(view("activity", """{"dashboard_filter": false, "columns": ["account"]}"""))
        compose.onNodeWithText("Session 1").assertIsDisplayed()
        compose.onNodeWithContentDescription("Filter and view").performClick()
        formTab("View").performClick()
        compose.onNodeWithText("Show the account").performScrollTo().assertIsOn()
        compose.onNodeWithText("Show the machine").performScrollTo().performClick()
        formTab("Project and machine").performClick()
        compose.onNode(hasText("desk") and hasClickAction()).performScrollTo().performClick()
        assertEquals(
            jsonObjectOf("""{"dashboard_filter": false, "columns": ["machine", "account"], "filter": {"machine": {"include": ["desk"]}}}"""),
            views.views.single().settings,
        )
        compose.onNodeWithContentDescription("Back").performClick()
        compose.waitForIdle()
        assertEquals(listOf("desk"), asked.last().first.filter.machine.include)
        compose.onNodeWithText("shop · laptop · work").assertIsDisplayed()
    }

    @Test
    @Config(qualifiers = "w320dp-h891dp-night")
    fun showsInTheDarkToo() {
        entries = listOf(entry(1) { copy(kind = ActivityKind.Stuck) })
        show(view("activity"))
        compose.onNodeWithText("Possibly stuck").assertIsDisplayed()
    }

    @Test
    fun aViewOfEachIsMadeWithTheDesktopsDefaults() {
        for (type in listOf(ActivityType(sample), NotificationsType(sample))) assertEquals(FeedSettings().toJson(), type.newSettings())
        assertEquals(listOf(GroupLevel.Machine, GroupLevel.Account), FeedSettings.COLUMNS)
        assertEquals(listOf("sessions", "activity", "notifications", "hours"), viewTypesOf(sample).all.map { it.id })
    }
}
