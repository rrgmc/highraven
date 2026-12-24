package com.rangelreale.highraven.ui

import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.test.assertHasClickAction
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTouchInput
import com.rangelreale.highraven.OpenSession
import com.rangelreale.highraven.OpenSession.Found
import com.rangelreale.highraven.SessionMarks
import com.rangelreale.highraven.SessionTarget
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.ChangeAnswer
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.SessionChange
import com.rangelreale.highraven.live.Trouble
import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.Category
import com.rangelreale.highraven.meaning.CategorySource
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionCategory
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.store.ViewList
import kotlinx.coroutines.CompletableDeferred
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp")
class SessionMenuTest {
    @get:Rule
    val compose = createComposeRule()

    private val categories = Categories(
        listOf(Category(3, "Client work", "#aa0000"), Category(4, "Tools", "#00aa00")),
        mapOf("example/shop" to 3),
    )
    private val board = SampleBoard(SampleBoard.connected.let { it.copy(data = it.data.copy(categories = categories)) })
    private val asked = mutableListOf<Pair<String, SessionChange>>()
    private val archive = SessionChange.Archive(true)

    private fun answer(how: suspend (id: String, change: SessionChange) -> ChangeAnswer) {
        board.changes = { id, change ->
            asked += id to change
            how(id, change)
        }
    }

    /** As the collector does: it changes the session, tells of it, and says yes. */
    private fun obey() {
        val all = board.state.value.data.sessions
        answer { id, change ->
            change({ state ->
                when (change) {
                    is SessionChange.Archive ->
                        if (change.isArchived) state.filter { it.id != id } else all
                    is SessionChange.SetCategory -> state.map {
                        if (it.id == id) it.copy(category = SessionCategory(change.category ?: 0, source = CategorySource.Manual)) else it
                    }
                    is SessionChange.SetAside -> state.map {
                        val kind = if (change.wait == null) StatusKind.NeedsYou else StatusKind.SetAside
                        if (it.id == id) it.copy(status = SessionStatus(kind)) else it
                    }
                }
            })
            ChangeAnswer.Done
        }
    }

    private fun change(how: (List<Session>) -> List<Session>) {
        board.state.value = board.state.value.let { it.copy(data = it.data.copy(sessions = how(it.data.sessions))) }
    }

    private fun show(details: Session? = null, view: View = ViewList.byProjectView("By project")) = compose.setContent {
        val scope = rememberCoroutineScope()
        val marks = remember { SessionMarks(scope, board) }
        val messages = remember { SnackbarHostState() }
        val state: BoardState by board.state.collectAsState()
        CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
            HighRavenTheme {
                ChangeMessages(state, marks, messages)
                WithSessionMenu(state, marks, details) {
                    if (details == null) {
                        Shell(state, ShellActions(), messages, Views(listOf(view)), remember { Look() })
                    } else {
                        val open = OpenSession(SessionTarget(details.id), Found.Here, details, SampleBoard.now)
                        SessionScreen(state, open, null, SessionActions(), messages = messages)
                    }
                }
            }
        }
    }

    private fun text(text: String) = compose.onNodeWithText(text, substring = true, useUnmergedTree = true)

    private fun inMenu(text: String) = compose.onNode(hasText(text, substring = true) and hasClickAction() and hasAnyAncestor(isDialog()))

    private fun press(title: String) = compose.onNodeWithText(title, useUnmergedTree = true).performTouchInput { longClick() }

    @Test
    fun aLongPressArchivesAndUndoBringsItBack() {
        obey()
        show()
        press("Speed up the tests")
        inMenu("Archive").performClick()
        text("Archived: Speed up the tests").assertIsDisplayed()
        assertEquals(listOf<Pair<String, SessionChange>>("claude:2" to archive), asked)
        text("1/2 Share the database").assertDoesNotExist()
        compose.onNodeWithText("Undo").performClick()
        text("1/2 Share the database").assertIsDisplayed()
        text("Unarchived: Speed up the tests").assertIsDisplayed()
        assertEquals("claude:2" to SessionChange.Archive(false), asked.last())
    }

    @Test
    fun aQuestionIsSetAsideAndTakenBack() {
        obey()
        show()
        press("Add a search field")
        inMenu("Set aside").performClick()
        text("Set aside: Add a search field").assertIsDisplayed()
        assertEquals("claude:1" to SessionChange.SetAside("e1"), asked.last())
        // It stays in the view, with its question.
        text("Should the search also look in old orders?").assertIsDisplayed()
        press("Add a search field")
        inMenu("Take back").performClick()
        text("Taken back: Add a search field").assertIsDisplayed()
        assertEquals("claude:1" to SessionChange.SetAside(null), asked.last())
    }

    @Test
    fun onlyWhatNeedsMeCanBeSetAside() {
        show()
        press("Speed up the tests")
        inMenu("Archive").assertIsDisplayed()
        inMenu("Set aside").assertDoesNotExist()
    }

    @Test
    fun theDetailsSayThatItIsSetAside() {
        val session = board.state.value.data.sessions.first()
        show(details = session.copy(status = SessionStatus(StatusKind.SetAside)))
        text("Set aside for later").assertIsDisplayed()
        text("Should the search also look in old orders?").assertIsDisplayed()
    }

    @Test
    fun theMenuLeadsToTheCategory() {
        show()
        press("Add a search field")
        inMenu("Archive").assertIsDisplayed()
        inMenu("Category…").performClick()
        text("For this session alone").assertIsDisplayed()
    }

    @Test
    fun anArchivedRowOfAViewHasItToo() {
        board.state.value = board.state.value.let { state ->
            val (archived, others) = state.data.sessions.partition { it.title == "Write the install steps" }
            state.copy(data = state.data.copy(sessions = others, archived = archived.map { it.copy(isArchived = true) }))
        }
        val first = ViewList.byProjectView("By project")
        show(view = first.copy(settings = SessionListSettings(archived = true).toJson()))
        press("Write the install steps")
        inMenu("Unarchive").assertIsDisplayed()
    }

    @Test
    fun talkBackHasItAsAnAction() {
        show()
        val row = compose.onNode(hasText("Speed up the tests", substring = true) and hasClickAction())
        val actions = row.fetchSemanticsNode().config.getOrNull(SemanticsActions.CustomActions).orEmpty()
        assertEquals(listOf("Archive or set the category…"), actions.map { it.label })
        compose.runOnUiThread { assertTrue(actions.single().action()) }
        inMenu("Archive").assertIsDisplayed()
    }

    /** The row stays as it is until the collector has said so. */
    @Test
    fun itSaysThatAChangeIsUnderWay() {
        val answers = CompletableDeferred<ChangeAnswer>()
        answer { _, _ -> answers.await() }
        show()
        press("Speed up the tests")
        inMenu("Archive").performClick()
        text("Archiving…").assertIsDisplayed()
        text("1/2 Share the database").assertIsDisplayed()
        press("Speed up the tests")
        inMenu("It leaves the views").assertIsNotEnabled()
        answers.complete(ChangeAnswer.Refused)
        text("Home did not take the change.").assertIsDisplayed()
        text("Archiving…").assertDoesNotExist()
        inMenu("It leaves the views").assertHasClickAction()
    }

    @Test
    fun theCategoryIsOfThisSessionAlone() {
        obey()
        show()
        press("Speed up the tests")
        inMenu("Category…").performClick()
        inMenu("The project's default").assertIsSelected()
        text("example/shop: Client work").assertIsDisplayed()
        inMenu("Uncategorized").assertIsDisplayed()
        inMenu("Tools").performClick()
        text("Category Tools: Speed up the tests").assertIsDisplayed()
        assertEquals(listOf<Pair<String, SessionChange>>("claude:2" to SessionChange.SetCategory(4)), asked)

        // The one that it has already is no change.
        press("Speed up the tests")
        inMenu("Category…").performClick()
        inMenu("Tools").assertIsSelected().performClick()
        assertEquals(1, asked.size)
    }

    @Test
    fun withOldDataItIsOffAndSaysWhy() {
        show()
        press("Speed up the tests")
        board.state.value = board.state.value.copy(link = Link.Trying(SampleBoard.now, Trouble.NoAnswer))
        text("Nothing can be changed while Home is not connected.").assertIsDisplayed()
        inMenu("Archive").assertIsNotEnabled()
        inMenu("Category…").assertIsNotEnabled()
    }

    /** An archived session is not on the board, and its details stay. */
    @Test
    fun theDetailsOfAnArchivedOneOfferToBringItBack() {
        val archived = board.state.value.data.sessions.first { it.id == "claude:2" }.copy(isArchived = true)
        change { all -> all.filter { it.id != archived.id } }
        answer { _, _ -> ChangeAnswer.Unknown }
        show(details = archived)
        text("This session is archived.").assertIsDisplayed()
        compose.onNodeWithText("Unarchive").performClick()
        assertEquals(listOf<Pair<String, SessionChange>>("claude:2" to SessionChange.Archive(false)), asked)
        // In the test no board comes to show it, so the refusal ends it.
        text("Home does not know this session any more.").assertIsDisplayed()
        compose.onNodeWithContentDescription("Unarchive or set the category…").performClick()
        inMenu("Unarchive").assertIsDisplayed()
    }

    @Test
    @Config(fontScale = 2f)
    fun everyChoiceCanBeReachedWithLargeText() {
        show(details = board.state.value.data.sessions.first().copy(title = "A very long title that goes on, ".repeat(8)))
        compose.onNodeWithContentDescription("Archive or set the category…").performClick()
        inMenu("Category…").performScrollTo().performClick()
        inMenu("The project's default").performScrollTo().assertIsDisplayed()
    }
}
