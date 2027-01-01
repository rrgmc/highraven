package com.rangelreale.highraven.ui

import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertHasClickAction
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasScrollToNodeAction
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performScrollToNode
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTextReplacement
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
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionCategory
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.sampleAttention
import com.rangelreale.highraven.store.ViewList
import kotlinx.coroutines.CompletableDeferred
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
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
                    is SessionChange.SetLevel -> state.map {
                        val kept = it.attention?.takeIf { its -> its.level == change.level.id } ?: SessionAttention(change.level.id, since = SampleBoard.now)
                        if (it.id != id) it else it.with(kept.copy(note = change.note ?: kept.note).takeUnless { change.level.isDefault })
                    }
                    is SessionChange.SetTitle -> state.map {
                        val own = if (it.isRenamed) it.originalTitle else it.title
                        if (it.id != id) it else it.copy(title = change.title ?: own, isRenamed = change.title != null, originalTitle = own.takeIf { change.title != null }.orEmpty())
                    }
                    is SessionChange.SetSwitch -> state.map {
                        if (it.id == id) it.copy(switches = it.switches - change.choice.id + listOfNotNull(change.choice.id.takeIf { change.isOn })) else it
                    }
                }
            })
            ChangeAnswer.Done
        }
    }

    private fun withAttention() {
        board.state.value = board.state.value.let { it.copy(data = it.data.copy(attention = sampleAttention)) }
    }

    private fun withRenaming() {
        board.state.value = board.state.value.let { it.copy(data = it.data.copy(canRename = true)) }
    }

    private fun Session.with(attention: SessionAttention?) = copy(attention = attention)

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
        inMenu("Set aside").assertDoesNotExist() // It does not need me.
        inMenu("Attention…").assertDoesNotExist() // Its levels are not loaded yet.
        inMenu("Hide").performClick()
        text("Hidden: Speed up the tests").assertIsDisplayed()
        assertEquals(listOf<Pair<String, SessionChange>>("claude:2" to archive), asked)
        text("1/2 Share the database").assertDoesNotExist()
        compose.onNodeWithText("Undo").performClick()
        text("1/2 Share the database").assertIsDisplayed()
        text("No longer hidden: Speed up the tests").assertIsDisplayed()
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
    fun theDetailsSayThatItIsSetAside() {
        val session = board.state.value.data.sessions.first()
        show(details = session.copy(status = SessionStatus(StatusKind.SetAside)))
        text("Set aside for later").assertIsDisplayed()
        text("Should the search also look in old orders?").assertIsDisplayed()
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
        inMenu("Unhide").assertIsDisplayed()
    }

    @Test
    fun talkBackHasItAsAnAction() {
        show()
        val row = compose.onNode(hasText("Speed up the tests", substring = true) and hasClickAction())
        val actions = row.fetchSemanticsNode().config.getOrNull(SemanticsActions.CustomActions).orEmpty()
        assertEquals(listOf("Hide or set the category…"), actions.map { it.label })
        compose.runOnUiThread { assertTrue(actions.single().action()) }
        inMenu("Hide").assertIsDisplayed()
    }

    /** The row stays as it is until the collector has said so. */
    @Test
    fun itSaysThatAChangeIsUnderWay() {
        val answers = CompletableDeferred<ChangeAnswer>()
        answer { _, _ -> answers.await() }
        show()
        press("Speed up the tests")
        inMenu("Hide").performClick()
        text("Hiding…").assertIsDisplayed()
        text("1/2 Share the database").assertIsDisplayed()
        press("Speed up the tests")
        inMenu("It leaves the views").assertIsNotEnabled()
        answers.complete(ChangeAnswer.Refused)
        text("Home did not take the change.").assertIsDisplayed()
        text("Hiding…").assertDoesNotExist()
        inMenu("It leaves the views").assertHasClickAction()
    }

    @Test
    fun theCategoryIsOfThisSessionAlone() {
        obey()
        show()
        press("Speed up the tests")
        inMenu("Category…").performClick()
        text("For this session alone").assertIsDisplayed()
        inMenu("The project's default").assertIsSelected()
        text("shop: Client work").assertIsDisplayed()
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
        inMenu("Hide").assertIsNotEnabled()
        inMenu("Category…").assertIsNotEnabled()
    }

    /** An archived session is not on the board, and its details stay. */
    @Test
    fun theDetailsOfAnArchivedOneOfferToBringItBack() {
        val archived = board.state.value.data.sessions.first { it.id == "claude:2" }.copy(isArchived = true)
        change { all -> all.filter { it.id != archived.id } }
        answer { _, _ -> ChangeAnswer.Unknown }
        show(details = archived)
        text("This session is hidden.").assertIsDisplayed()
        compose.onNodeWithText("Unhide").performClick()
        assertEquals(listOf<Pair<String, SessionChange>>("claude:2" to SessionChange.Archive(false)), asked)
        // In the test no board comes to show it, so the refusal ends it.
        text("Home does not know this session any more.").assertIsDisplayed()
        compose.onNodeWithContentDescription("Unhide or set the category…").performClick()
        inMenu("Unhide").assertIsDisplayed()
    }

    private val held = sampleAttention.levels[2]

    private fun inDialog(text: String) = compose.onNode(hasText(text) and hasClickAction() and hasAnyAncestor(isDialog()))

    private fun textField() = compose.onNode(hasSetTextAction() and hasAnyAncestor(isDialog()))

    @Test
    fun theLevelsAreTheCollectorsList() {
        withAttention()
        obey()
        show()
        press("Speed up the tests")
        inMenu("Attention…").assert(hasText("Normal")).performClick()
        text("How much this session may disturb you").assertIsDisplayed()
        val tops = sampleAttention.levels.map { level ->
            val row = inMenu(level.about)
            row.assert(hasText(level.name))
            // TalkBack says which one is the current one.
            if (level.isDefault) row.assertIsSelected() else row.assertIsNotSelected()
            row.fetchSemanticsNode().boundsInRoot.top
        }
        assertEquals("in the order of the list", tops.sorted(), tops)
        // The default level has none.
        inMenu("Note…").assertIsNotEnabled()

        inMenu("Waits for something outside.").performClick()
        text("On Hold: Speed up the tests").assertIsDisplayed()
        assertEquals(listOf<Pair<String, SessionChange>>("claude:2" to SessionChange.SetLevel(held)), asked)

        // One that no version of the app knows can be chosen too. The current one again is no change.
        press("Speed up the tests")
        inMenu("Attention…").assert(hasText("On Hold since just now")).performClick()
        inMenu("Waits for something outside.").assertIsSelected().performClick()
        assertEquals(1, asked.size)
        press("Speed up the tests")
        inMenu("Attention…").performClick()
        inMenu("A level of a newer collector.").performClick()
        text("Later On: Speed up the tests").assertIsDisplayed()
        assertEquals("later_on", board.state.value.data.find("claude:2")?.attention?.level)
        press("Speed up the tests")
        inMenu("Attention…").performClick()
        inMenu("As your settings say.").performClick()
        text("Normal: Speed up the tests").assertIsDisplayed()
        assertNull(board.state.value.data.find("claude:2")?.attention)
    }

    // Wider than this, Robolectric never comes to rest while a dialog has a text field with the focus.
    @Test
    @Config(qualifiers = "w320dp-h891dp")
    fun theNoteIsOneLineOfAtMost200Characters() {
        withAttention()
        obey()
        change { all -> all.map { if (it.id == "claude:2") it.with(SessionAttention("held", since = SampleBoard.now)) else it } }
        show()
        fun open() {
            press("Speed up the tests")
            inMenu("Attention…").performClick()
            inMenu("Note…").performClick()
        }
        open()
        textField().assertIsFocused().performTextInput("  waits for the design team ")
        inDialog("Save").performClick()
        text("Note saved: Speed up the tests").assertIsDisplayed()
        assertEquals("claude:2" to SessionChange.SetLevel(held, "waits for the design team"), asked.last())
        text("waits for the design team").assertIsDisplayed()

        // The same again is no change.
        open()
        textField().assert(hasText("waits for the design team", substring = true))
        inDialog("Save").performClick()
        assertEquals(1, asked.size)

        // What is too long is cut, and no character in two.
        open()
        textField().performTextReplacement("a".repeat(199) + "\uD83D\uDE80 and more")
        text("199 of 200 characters").assertIsDisplayed()
        inDialog("Save").performClick()
        assertEquals("claude:2" to SessionChange.SetLevel(held, "a".repeat(199)), asked.last())

        open()
        compose.onNodeWithContentDescription("Clear the note").performClick()
        inDialog("Save").performClick()
        text("Note removed: Speed up the tests").assertIsDisplayed()
        assertEquals("claude:2" to SessionChange.SetLevel(held, ""), asked.last())
    }

    /** My next prompt can end the level while I write. */
    @Test
    @Config(qualifiers = "w320dp-h891dp")
    fun aLevelThatEndsMeanwhileTakesNoNote() {
        withAttention()
        obey()
        change { all -> all.map { if (it.id == "claude:2") it.with(SessionAttention("held")) else it } }
        show()
        press("Speed up the tests")
        inMenu("Attention…").performClick()
        inMenu("Note…").performClick()
        textField().performTextInput("The vendor")
        change { all -> all.map { it.with(null) } }
        text("Its level has ended").assertIsDisplayed()
        inDialog("Save").assertIsNotEnabled()
        change { all -> all.map { if (it.id == "claude:2") it.with(SessionAttention("quiet")) else it } }
        inDialog("Save").performClick()
        assertEquals("the level that it has now", "claude:2" to SessionChange.SetLevel(sampleAttention.levels[3], "The vendor"), asked.last())
    }

    @Test
    @Config(qualifiers = "w320dp-h891dp")
    fun aSessionIsRenamedAndGetsItsOwnTitleBack() {
        withRenaming()
        obey()
        show()
        press("Speed up the tests")
        inMenu("Restore original title").assertDoesNotExist()
        inMenu("Rename…").performClick()
        textField().assertIsFocused().assert(hasText("Speed up the tests"))
        text("18 of 80 characters").assertIsDisplayed()
        textField().performTextReplacement("  Faster  tests ")
        inDialog("Save").performClick()
        text("Renamed: Faster tests").assertIsDisplayed()
        assertEquals(listOf<Pair<String, SessionChange>>("claude:2" to SessionChange.SetTitle("Faster tests")), asked)
        compose.onNodeWithContentDescription("Renamed, was “Speed up the tests”", substring = true, useUnmergedTree = true).assertExists()

        // The same again is no change.
        press("Faster tests")
        inMenu("Rename…").performClick()
        text("Original title: Speed up the tests").assertIsDisplayed()
        inDialog("Save").performClick()
        assertEquals(1, asked.size)

        press("Faster tests")
        inMenu("Restore original title").assert(hasText("Speed up the tests")).performClick()
        text("Original title restored: Speed up the tests").assertIsDisplayed()
        assertEquals("claude:2" to SessionChange.SetTitle(null), asked.last())
        compose.onNodeWithContentDescription("Renamed, was", substring = true, useUnmergedTree = true).assertDoesNotExist()
    }

    @Test
    @Config(qualifiers = "w320dp-h891dp")
    fun anEmptyTitleRestoresAndALongOneIsCut() {
        withRenaming()
        obey()
        show()
        fun open(title: String) {
            press(title)
            inMenu("Rename…").performClick()
        }
        // What is too long is cut, and an emoji is one character, as the collector counts.
        open("Speed up the tests")
        textField().performTextReplacement("\uD83D\uDE80" + "a".repeat(90))
        text("80 of 80 characters").assertIsDisplayed()
        inDialog("Save").performClick()
        val long = "\uD83D\uDE80" + "a".repeat(79)
        assertEquals("claude:2" to SessionChange.SetTitle(long), asked.last())

        open(long)
        compose.onNodeWithContentDescription("Clear the title").performClick()
        inDialog("Save").performClick()
        assertEquals("claude:2" to SessionChange.SetTitle(null), asked.last())
        text("Original title restored: Speed up the tests").assertIsDisplayed()

        // Nothing is made while it is not connected, and what I typed stays.
        open("Speed up the tests")
        textField().performTextReplacement("Faster tests")
        board.state.value = board.state.value.copy(link = Link.Trying(SampleBoard.now, Trouble.NoAnswer))
        text("Nothing can be changed while Home is not connected.").assertIsDisplayed()
        inDialog("Save").assertIsNotEnabled()
        board.state.value = board.state.value.copy(link = Link.Connected)
        textField().assert(hasText("Faster tests"))
        assertEquals(2, asked.size)
    }

    /** An old collector does not know the request. What another one renamed stays as it is. */
    @Test
    fun withoutTheRequestNeitherCommandIsThere() {
        change { all -> all.map { if (it.id == "claude:2") it.copy(isRenamed = true, originalTitle = "Tests") else it } }
        show()
        press("Speed up the tests")
        inMenu("Hide").assertIsDisplayed()
        inMenu("Rename…").assertDoesNotExist()
        inMenu("Restore original title").assertDoesNotExist()
    }

    @Test
    fun thePageOfARenamedSessionHasItsOriginalTitle() {
        withRenaming()
        val session = board.state.value.data.sessions.first().copy(title = "The search", isRenamed = true, originalTitle = "Add a search field")
        change { all -> all.map { if (it.id == session.id) session else it } }
        obey()
        show(details = session)
        text("Renamed, was “Add a search field”").assertIsDisplayed()
        compose.onNode(hasScrollToNodeAction()).performScrollToNode(hasText("Original title"))
        text("Original title").assertIsDisplayed()
        compose.onNodeWithContentDescription("Set the category and more…").performClick()
        inMenu("Rename…").assertIsDisplayed()
        inMenu("Restore original title").performClick()
        assertEquals("claude:1" to SessionChange.SetTitle(null), asked.single())
    }

    @Test
    fun aSwitchIsACommandWithATick() {
        withAttention()
        obey()
        show()
        press("Speed up the tests")
        for (choice in sampleAttention.switches) inMenu(choice.about).assert(hasText(choice.name)).assertIsOff()
        inMenu("Work without an end.").performClick()
        text("Marked as Ongoing: Speed up the tests").assertIsDisplayed()
        press("Speed up the tests")
        inMenu("Work without an end.").assertIsOn()
        // One that no version of the app knows.
        inMenu("A switch of a newer collector.").assertIsOff().performClick()
        assertEquals(listOf("endless", "starred"), board.state.value.data.find("claude:2")?.switches)
        press("Speed up the tests")
        inMenu("Attention…").performClick()
        inMenu("Work without an end.").performScrollTo().assertIsOn().performClick()
        text("No longer marked as Ongoing: Speed up the tests").assertIsDisplayed()
        assertEquals("claude:2" to SessionChange.SetSwitch(sampleAttention.switches[0], false), asked.last())
        assertEquals(listOf("starred"), board.state.value.data.find("claude:2")?.switches)
    }

    /** As with any other change: nothing is made here, and it says why. */
    @Test
    fun aLevelThatIsRefusedOrAskedForOfflineChangesNothing() {
        withAttention()
        answer { _, _ -> ChangeAnswer.Refused }
        show()
        press("Speed up the tests")
        inMenu("Attention…").performClick()
        inMenu("Never counts.").performClick()
        text("Home did not take the change.").assertIsDisplayed()
        compose.onNodeWithContentDescription("Attention: Muted", substring = true, useUnmergedTree = true).assertDoesNotExist()

        press("Speed up the tests")
        inMenu("Attention…").performClick()
        board.state.value = board.state.value.copy(link = Link.Trying(SampleBoard.now, Trouble.NoAnswer))
        text("Nothing can be changed while Home is not connected.").assertIsDisplayed()
        inMenu("Never counts.").assertIsNotEnabled()
        inMenu("Work without an end.").performScrollTo().assertIsNotEnabled()
        board.state.value = board.state.value.copy(link = Link.Connected)
        inMenu("Never counts.").assertIsEnabled()
        // The same while the user has paused the app.
        board.state.value = board.state.value.copy(link = Link.Paused(SampleBoard.now))
        text("Nothing can be changed while Home is not connected.").assertIsDisplayed()
        inMenu("Never counts.").assertIsNotEnabled()
        inMenu("Work without an end.").performScrollTo().assertIsNotEnabled()
        assertEquals(1, asked.size)
    }

    @Test
    fun thePageSaysItInWordsAndItsMenuHasTheChoices() {
        withAttention()
        val since = SampleBoard.now.minusSeconds(12 * 24 * 3600)
        val session = board.state.value.data.sessions.first()
            .copy(attention = SessionAttention("held", "waits for the design team", since), switches = listOf("endless", "favorite", "gone_since"))
        change { all -> all.map { if (it.id == session.id) session else it } }
        obey()
        show(details = session)
        text("On Hold for 12 days: waits for the design team").assertIsDisplayed()
        // Each is under "About" too.
        for (name in listOf("Ongoing", "Favorite")) {
            compose.onAllNodesWithText(name, useUnmergedTree = true).onFirst().assertIsDisplayed()
        }
        // One that is not in the list goes by its ID.
        text("Gone since").assertIsDisplayed()
        text("Its level leaves it out").performScrollTo().assertIsDisplayed()
        // What each does is under "About".
        for (about in listOf("Waits for something outside.", "Work without an end.", "Easy to find.")) {
            compose.onNode(hasScrollToNodeAction()).performScrollToNode(hasText(about))
        }
        compose.onAllNodesWithText("Attention…").assertCountEquals(0)
        compose.onNodeWithContentDescription("Set the category and more…").performClick()
        inMenu("Attention…").performClick()
        inMenu("Waits for something outside.").assertIsSelected()
        inMenu("Never counts.").performClick()
        assertEquals("claude:1" to SessionChange.SetLevel(sampleAttention.levels[3]), asked.single())
    }

    @Test
    @Config(fontScale = 2f)
    fun everyChoiceCanBeReachedWithLargeText() {
        show(details = board.state.value.data.sessions.first().copy(title = "A very long title that goes on, ".repeat(8)))
        compose.onNodeWithContentDescription("Set the category and more…").performClick()
        // It would hide what one looks at.
        compose.onAllNodesWithText("Hide").assertCountEquals(0)
        inMenu("Category…").performScrollTo().performClick()
        inMenu("The project's default").performScrollTo().assertIsDisplayed()
    }
}
