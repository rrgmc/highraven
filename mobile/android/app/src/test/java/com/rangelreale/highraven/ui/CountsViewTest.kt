package com.rangelreale.highraven.ui

import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.hasScrollToNodeAction
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.junit4.StateRestorationTester
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollToNode
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.CountsView
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionCountsSettings
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE) // else a letter has no width
@Config(qualifiers = "w411dp-h891dp")
class CountsViewTest {
    @get:Rule
    val compose = createComposeRule()

    private val sample = SampleBoard()
    private val restoration = StateRestorationTester(compose)
    private var views by mutableStateOf(Views())
    private val opened = mutableListOf<String>()

    private fun show(settings: String = "{}") {
        views = Views(listOf(View("counts", "Counts", View.COUNTS, checkNotNull(jsonObjectOf(settings)))))
        val types = viewTypesOf(sample)
        restoration.setContent {
            val board by sample.state.collectAsState()
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }, LocalPillLooks provides board.data.looks) {
                HighRavenTheme {
                    val actions = ShellActions(onOpen = { opened += it.id }, onViews = { how -> views = how(views) })
                    Shell(board, actions, views = views, look = rememberLook(), types = types)
                }
            }
        }
        compose.waitForIdle()
    }

    private fun box(spoken: String) = compose.onNodeWithContentDescription(spoken)

    private fun text(text: String) = compose.onNodeWithText(text, substring = true, useUnmergedTree = true)

    @Test
    fun aTapOnABoxListsItsSessions() {
        show()
        box("example/shop: 2 sessions, 1 needs input").assertIsDisplayed()
        box("example/shop · Needs you: 1 session, 1 needs input").assertIsDisplayed()
        box("example/shop · Working: 1 session").performClick()
        text("Speed up the tests").assertIsDisplayed()
        text("Add a search field").assertDoesNotExist()
        restoration.emulateSavedInstanceStateRestore()
        text("Speed up the tests").performClick()
        assertEquals(listOf("claude:2"), opened)
        text("shop · Working").performClick()
        box("example/docs · Finished: 1 session").assertIsDisplayed()
    }

    @Test
    fun aHeadingListsAllOfItInTheGroupsBelowIt() {
        show()
        box("example/shop: 2 sessions, 1 needs input").performClick()
        text("Speed up the tests").assertIsDisplayed()
        text("Add a search field").assertIsDisplayed()
        text("Write the install steps").assertDoesNotExist()
        // Of the state itself, whose session says it too.
        compose.onAllNodesWithText("Working", useUnmergedTree = true).onFirst().assertExists()
    }

    @Test
    fun everyLookHasEveryBox() {
        show()
        for (view in CountsView.entries) for (isCentered in listOf(false, true)) {
            compose.runOnIdle {
                val settings = SessionCountsSettings(view = view, centered = isCentered).toJson()
                views = views.changed("counts") { it.copy(settings = settings) }
            }
            for (name in listOf("example/shop: 2 sessions, 1 needs input", "example/shop · Working: 1 session", "example/docs · Finished: 1 session")) {
                compose.onAllNodes(hasScrollToNodeAction())[0].let { if (view != CountsView.Table) it.performScrollToNode(hasContentDescription(name)) }
                box(name).assertExists()
            }
        }
    }

    private fun leftOf(name: String) = compose.onAllNodesWithText(name, useUnmergedTree = true).onFirst().fetchSemanticsNode().boundsInRoot.left

    /** What was chosen for a pill, and the logo of an agent, but never the icon that all others have. */
    @Test
    fun aGroupHasTheIconThatWasChosenForIt() {
        val sessions = listOf("air" to "claude", "book" to "unheard-of").map { (machine, agent) ->
            Session(id = machine, state = SessionState.Working, machine = machine, agent = agent)
        }
        // Else the icon shows only once the set is read.
        PillIcons.now(RuntimeEnvironment.getApplication().assets)
        val looks = PillLooks().with(ChosenLook("machine", "air", PillLook(icon = "lucide:laptop")))
        sample.state.value = sample.state.value.let { it.copy(data = it.data.copy(sessions = sessions, looks = looks)) }
        show("""{"group": ["machine", "agent"]}""")
        for (view in CountsView.entries) {
            fun lefts(hasIcons: Boolean): List<Float> {
                compose.runOnIdle {
                    val settings = SessionCountsSettings(group = listOf(GroupLevel.Machine, GroupLevel.Agent), view = view, groupIcons = hasIcons).toJson()
                    views = views.changed("counts") { it.copy(settings = settings) }
                }
                compose.waitForIdle()
                // The columns of a table have their icons above the names.
                val names = listOf("air", "book") + if (view == CountsView.Table) emptyList() else listOf("claude", "unheard-of").map(Texts::agent)
                return names.map(::leftOf)
            }
            val without = lefts(false)
            val moved = lefts(true).zip(without) { after, before -> after - before > 8 }
            assertEquals("$view", listOf(true, false, true, false).take(moved.size), moved)
        }
    }

    private fun having(vararg states: String) {
        val sessions = states.map { Session(id = it, state = SessionState.Working, machine = it) }
        sample.state.value = sample.state.value.let { it.copy(data = it.data.copy(sessions = sessions)) }
    }

    /** How many boxes are in each line, and whether all have one width. */
    private fun lines(names: List<String>): List<Int> {
        val places = names.map { box("$it: 1 session").fetchSemanticsNode().boundsInRoot }
        val lines = places.groupBy { it.top }.values.map { it.size }
        if (lines.size == 1) assertTrue("$places", places.maxOf { it.width } - places.minOf { it.width } <= 1f)
        return lines
    }

    /** Of the three only the first is short. Whole, each would need a line of its own. */
    @Test
    fun theBoxesOfAGroupStayInOneLineWhileTheirNamesCanBeRead() {
        val names = listOf("air", "the-computer-in-the-office", "the-computer-in-the-kitchen")
        having(*names.toTypedArray())
        for (view in listOf("boxes", "lines")) {
            if (view == "boxes") show("""{"group": ["machine"]}""")
            compose.runOnIdle { views = views.changed("counts") { it.copy(settings = checkNotNull(jsonObjectOf("""{"group": ["machine"], "view": "$view"}"""))) } }
            compose.waitForIdle()
            assertEquals(view, listOf(3), lines(names))
        }
    }

    /** With less room for each than about 8 letters, they have whole names on more lines. */
    @Test
    fun tooManyBoxesHaveMoreLines() {
        val names = List(7) { "the-computer-of-room-$it" }
        having(*names.toTypedArray())
        show("""{"group": ["machine"]}""")
        assertEquals(listOf(2, 2, 2, 1), lines(names))
    }

    @Test
    fun withoutGroupsOneBoxHasAll() {
        show("""{"group": [], "view": "table"}""")
        box("All sessions: 3 sessions, 1 needs input").performClick()
        for (title in listOf("Speed up the tests", "Add a search field", "Write the install steps")) text(title).assertExists()
    }

    @Test
    fun aGroupThatEmptiesKeepsItsName() {
        show()
        box("example/docs · Finished: 1 session").performClick()
        compose.runOnIdle {
            val state = sample.state.value
            sample.state.value = state.copy(data = state.data.copy(sessions = state.data.sessions.filter { it.project != "example/docs" }))
        }
        text("docs · Finished").assertIsDisplayed()
        text("No sessions here now").assertIsDisplayed()
    }

    @Test
    fun saysWhyThereIsNone() {
        show("""{"filter": {"machine": {"include": ["phone"]}}}""")
        text("The filter of this view lets no session through.").assertIsDisplayed()
    }
}
