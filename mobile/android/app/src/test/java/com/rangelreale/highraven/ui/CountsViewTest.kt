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
import com.rangelreale.highraven.meaning.CountsView
import com.rangelreale.highraven.meaning.SessionCountsSettings
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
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
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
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
        box("example/shop · Needs input: 1 session, 1 needs input").assertIsDisplayed()
        box("example/shop · Working: 1 session").performClick()
        text("Speed up the tests").assertIsDisplayed()
        text("Add a search field").assertDoesNotExist()
        restoration.emulateSavedInstanceStateRestore()
        text("Speed up the tests").performClick()
        assertEquals(listOf("claude:2"), opened)
        text("example/shop · Working").performClick()
        box("example/docs · Idle: 1 session").assertIsDisplayed()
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
            for (name in listOf("example/shop: 2 sessions, 1 needs input", "example/shop · Working: 1 session", "example/docs · Idle: 1 session")) {
                compose.onAllNodes(hasScrollToNodeAction())[0].let { if (view != CountsView.Table) it.performScrollToNode(hasContentDescription(name)) }
                box(name).assertExists()
            }
        }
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
        box("example/docs · Idle: 1 session").performClick()
        compose.runOnIdle {
            val state = sample.state.value
            sample.state.value = state.copy(data = state.data.copy(sessions = state.data.sessions.filter { it.project != "example/docs" }))
        }
        text("example/docs · Idle").assertIsDisplayed()
        text("No sessions here now").assertIsDisplayed()
    }

    @Test
    fun saysWhyThereIsNone() {
        show("""{"filter": {"machine": {"include": ["phone"]}}}""")
        text("The filter of this view lets no session through.").assertIsDisplayed()
    }
}
